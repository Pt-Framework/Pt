import json
import os
from pathlib import Path
import re
import shutil
import subprocess


LIBRARY_TYPES = ("shared-library", "static-library", "header-library", "library")


def _bundle_names():
    names = {}
    raw = os.environ.get("PREBUILT_NAMES", "").strip()
    if not raw:
        return names
    for entry in re.split(r"[\s,;]+", raw):
        if not entry:
            continue
        ref_name, separator, bundle_name = entry.partition("=")
        if (not separator or not ref_name or not bundle_name
                or "/" in bundle_name or "\\" in bundle_name
                or bundle_name in (".", "..")):
            raise RuntimeError("Invalid PREBUILT_NAMES entry: {}".format(entry))
        names[ref_name] = bundle_name
    return names


def _unique(values):
    return list(dict.fromkeys(values))


def _package_type(dep):
    value = dep.package_type
    return getattr(value, "value", str(value))


def _setting(dep, name):
    value = dep.settings.get_safe(name)
    return str(value) if value is not None else ""


def _relative(path, root):
    path = Path(path)
    if not path.is_absolute():
        path = root / path
    path = Path(os.path.abspath(path))
    try:
        relative = path.relative_to(root)
        path.resolve(strict=True).relative_to(root.resolve(strict=True))
    except (ValueError, OSError, RuntimeError) as error:
        raise RuntimeError("Missing or outside-package path: {}".format(path)) from error
    return relative.as_posix()


def _directories(cpp, field, root, required=False):
    result = []
    for directory in getattr(cpp, field, None) or []:
        path = Path(directory)
        if not path.is_absolute():
            path = root / path
        if not path.exists() and not required:
            continue
        relative = _relative(path, root)
        if not path.is_dir():
            raise RuntimeError("Expected package directory: {}".format(path))
        result.append(relative)
    return _unique(result)


def _usage(cpp, root):
    libs = list(cpp.libs or [])
    return {
        "libs": libs,
        "includedirs": _directories(cpp, "includedirs", root, required=True),
        "libdirs": _directories(cpp, "libdirs", root, required=bool(libs)),
        "bindirs": _directories(cpp, "bindirs", root),
        "defines": list(cpp.defines or []),
        "syslibs": list(cpp.system_libs or []),
        "frameworks": list(cpp.frameworks or []),
        "frameworkdirs": _directories(cpp, "frameworkdirs", root),
        "cflags": list(cpp.cflags or []),
        "cxxflags": list(cpp.cxxflags or []),
        "linkflags": _unique(list(cpp.sharedlinkflags or []) + list(cpp.exelinkflags or [])),
        "requires": list(cpp.requires or []),
    }


def _direct_host(dep):
    dependencies = dep.dependencies
    direct = getattr(dependencies, "direct_host", None)
    items = direct.items() if direct is not None else dependencies.items()
    return [(require, other) for require, other in items
            if not getattr(require, "build", False)
            and not getattr(require, "test", False)
            and (direct is not None or getattr(require, "direct", True))]


def _exports_link(dep, require, other):
    libs = getattr(require, "libs", False)
    headers = getattr(require, "headers", False)
    if not libs and not (_package_type(other) == "header-library" and headers):
        return False
    transitive = getattr(require, "transitive_libs", None)
    if transitive is None:
        transitive = _package_type(dep) in ("static-library", "header-library")
    return bool(transitive)


def _collect(graph, names):
    packages = []
    directories = set()
    for require, dep in graph.root.conanfile.dependencies.host.items():
        if getattr(require, "build", False) or getattr(require, "test", False):
            continue
        ref_name = str(dep.ref.name)
        name = names.get(ref_name, ref_name)
        directory = name
        if directory.casefold() in directories or directory in ("meta", "lib"):
            raise RuntimeError("Bundle directory collision: {}".format(directory))
        directories.add(directory.casefold())
        package_folder = getattr(dep, "package_folder", None)
        if not package_folder or not Path(package_folder).is_dir():
            raise RuntimeError("Missing host binary for {}; disable skip_binaries".format(dep.ref))
        package_type = _package_type(dep)
        if package_type not in LIBRARY_TYPES:
            raise RuntimeError("Unsupported host package type {}: {}".format(package_type, name))
        root = Path(os.path.abspath(package_folder))
        cpp = dep.cpp_info
        components = {str(component): _usage(info, root)
                      for component, info in cpp.components.items()}
        aggregate = cpp.aggregated_components() if cpp.components else cpp
        settings = {key: _setting(dep, key) for key in
                    ("os", "arch", "build_type", "compiler")}
        packages.append({
            "ref_name": ref_name, "name": name, "directory": directory,
            "root": root, "dep": dep, "version": str(dep.ref.version),
            "type": package_type, "settings": settings,
            "usage": _usage(aggregate, root), "components": components,
            "direct": _direct_host(dep),
        })
    if not packages:
        raise RuntimeError("Deployer received no host library packages")
    packages.sort(key=lambda package: package["name"])
    by_ref = {package["ref_name"]: package for package in packages}
    for package in packages:
        for require, other in package["direct"]:
            if str(other.ref.name) not in by_ref:
                raise RuntimeError("Missing dependency {} of {}".format(other.ref, package["name"]))
        package["depends"] = _unique([by_ref[str(other.ref.name)]["directory"]
                                      for require, other in package["direct"]])
        package["linkdepends"] = _unique([by_ref[str(other.ref.name)]["directory"]
                                          for require, other in package["direct"]
                                          if _exports_link(package["dep"], require, other)])
    return packages


def _copy_package(package, output):
    root = package["root"]
    destination = output / package["directory"]
    shutil.copytree(root, destination, symlinks=True)
    for directory, children, files in os.walk(root, followlinks=False):
        for name in children + files:
            source = Path(directory) / name
            if source.is_symlink():
                target = source.resolve(strict=True).relative_to(root.resolve(strict=True))
                copied = destination / source.relative_to(root)
                copied.unlink()
                copied.symlink_to(os.path.relpath(destination / target, copied.parent),
                                  target_is_directory=source.is_dir())


def _prefix_path(package, path):
    return "@prefix@/{}/{}".format(package["directory"], _relative(path, package["root"]))


def _find_library(package, usage, library, suffixes):
    root = package["root"]
    for suffix in suffixes:
        candidates = []
        for directory in usage["libdirs"]:
            for stem in _unique([library, "lib" + library]):
                path = root / directory / (stem + suffix)
                if path.is_file():
                    candidates.append(path)
        candidates = _unique(candidates)
        if len(candidates) > 1:
            raise RuntimeError("Ambiguous library {} in {}: {}".format(
                library, package["name"], candidates))
        if candidates:
            return candidates[0]
    raise RuntimeError("Missing library {} in {} ({})".format(
        library, package["name"], ", ".join(suffixes)))


def _import_dll(import_library):
    dumpbin = shutil.which("dumpbin")
    objdump = shutil.which("objdump")
    if dumpbin:
        command = [dumpbin, "/nologo", "/all", str(import_library)]
        pattern = r"(?im)^\s*DLL\s+name\s*:\s*(\S+\.dll)\s*$"
    elif objdump:
        command = [objdump, "-p", str(import_library)]
        pattern = r"(?im)^\s*DLL\s+Name\s*:\s*(\S+\.dll)\s*$"
    else:
        raise RuntimeError("DLL name differs from {}. Run Conan in an MSVC developer "
                           "environment (dumpbin), or provide objdump.".format(import_library))
    result = subprocess.run(command, capture_output=True, text=True, errors="replace", check=True)
    names = _unique(name.casefold() for name in re.findall(pattern, result.stdout))
    if len(names) != 1:
        raise RuntimeError("Cannot uniquely resolve DLL from {}: {}".format(import_library, names))
    return names[0]


def _windows_dll(package, usage, library, import_library):
    candidates = []
    for directory in _unique(usage["bindirs"] + usage["libdirs"] + ["bin", "lib"]):
        path = package["root"] / directory
        if path.is_dir():
            candidates.extend(child for child in path.iterdir()
                              if child.is_file() and child.suffix.casefold() == ".dll")
    candidates = _unique(candidates)
    names = {(library + ".dll").casefold(), ("lib" + library + ".dll").casefold()}
    matches = [path for path in candidates if path.name.casefold() in names]
    if not matches:
        dll_name = _import_dll(import_library)
        matches = [path for path in candidates if path.name.casefold() == dll_name]
    if len(matches) != 1:
        raise RuntimeError("Missing or ambiguous DLL for {} in {}: {}".format(
            library, package["name"], matches))
    return matches[0]


def _artifact(package, usage, library):
    system = package["settings"]["os"]
    shared = package["type"] == "shared-library"
    if package["type"] == "header-library":
        raise RuntimeError("Header-only package declares a library: {}".format(package["name"]))
    if package["type"] == "library":
        raise RuntimeError("Package {} must declare shared/static type or the shared option".format(
            package["name"]))
    if system == "Windows":
        suffixes = [".lib", ".dll.a"] if shared else [".lib", ".a"]
    elif shared:
        suffixes = [".dylib"] if system in ("Macos", "iOS", "tvOS", "watchOS") else [".so"]
    else:
        suffixes = [".a"]
    link = _find_library(package, usage, library, suffixes)
    artifact = {"type": "dylib" if shared else "archive", "location": _prefix_path(package, link)}
    if shared and system == "Windows":
        artifact["location"] = _prefix_path(package, _windows_dll(package, usage, library, link))
        artifact["link_location"] = _prefix_path(package, link)
    if not shared:
        artifact["link_languages"] = ["cpp"]
    configuration = package["settings"]["build_type"]
    if configuration:
        properties = {key: artifact.pop(key) for key in ("location", "link_location")
                      if key in artifact}
        artifact["configurations"] = {configuration: properties}
    return artifact


def _definitions(values):
    definitions = {}
    for definition in values:
        name, separator, value = definition.partition("=")
        value = value if separator else None
        if name in definitions and definitions[name] != value:
            raise RuntimeError("Conflicting compile definition: {}".format(name))
        definitions[name] = value
    return {"*": definitions} if definitions else {}


def _cps_usage(package, usage):
    unsupported = [field for field in ("cflags", "cxxflags", "linkflags", "frameworks")
                   if usage[field]]
    if unsupported:
        raise RuntimeError("CMake 4.3 cannot losslessly consume {} from {}: {}".format(
            ", ".join(unsupported), package["name"],
            {field: usage[field] for field in unsupported}))
    properties = {
        "includes": [_prefix_path(package, directory) for directory in usage["includedirs"]],
        "definitions": _definitions(usage["defines"]),
        "link_libraries": usage["syslibs"],
    }
    return {key: value for key, value in properties.items() if value}


def _free_component(name, used):
    candidate = name
    index = 1
    while candidate in used:
        candidate = "{}_{}".format(name, index)
        index += 1
    used.add(candidate)
    return candidate


def _component_reference(package, reference, packages_by_ref, requirements):
    if "::" in reference:
        ref_name, component = reference.split("::", 1)
        if ref_name not in packages_by_ref:
            raise RuntimeError("Unknown package component requirement: {}".format(reference))
        if ref_name not in {str(other.ref.name) for require, other in package["direct"]}:
            raise RuntimeError("Non-direct package component requirement: {}".format(reference))
        other = packages_by_ref[ref_name]
        if not other["components"] and component == ref_name:
            component = other["aggregate"]
        if component not in other["cps_components"]:
            raise RuntimeError("Unknown component requirement: {}".format(reference))
        requirements.setdefault(other["name"], {"components": []})["components"].append(component)
        return "{}:{}".format(other["name"], component)
    component = reference.removeprefix(":")
    if component not in package["components"]:
        raise RuntimeError("Unknown local component in {}: {}".format(package["name"], component))
    return ":" + component


def _dependency_usage(package, usage, packages_by_ref, requirements, flat):
    fields = {"requires": [], "compile_requires": [], "link_requires": [], "dyld_requires": []}
    fields["requires"] = [_component_reference(package, reference, packages_by_ref, requirements)
                          for reference in usage["requires"]]
    for require, other in package["direct"]:
        ref_name = str(other.ref.name)
        dependency = packages_by_ref[ref_name]
        name = dependency["name"]
        target = "{}:{}".format(name, dependency["aggregate"])
        transitive_headers = getattr(require, "transitive_headers", None)
        if transitive_headers is None:
            transitive_headers = package["type"] in ("static-library", "header-library")
        compile_usage = bool(getattr(require, "headers", False) and transitive_headers)
        link_usage = _exports_link(package["dep"], require, other)
        if flat and not usage["requires"] and (compile_usage or link_usage):
            field = ("requires" if compile_usage and link_usage else
                     "compile_requires" if compile_usage else "link_requires")
            fields[field].append(target)
            requirements.setdefault(name, {"components": []})["components"].append(
                dependency["aggregate"])
        if dependency["type"] == "shared-library" and (
                getattr(require, "libs", False) or getattr(require, "run", False)):
            if not link_usage:
                fields["dyld_requires"].append(target)
                requirements.setdefault(name, {"components": []})["components"].append(
                    dependency["aggregate"])
    return {key: _unique(value) for key, value in fields.items() if value}


def _cps_documents(packages):
    by_ref = {package["ref_name"]: package for package in packages}
    for package in packages:
        used = set(package["components"])
        aggregate = _free_component("package", used)
        package["aggregate"] = aggregate
        components = {}
        groups = package["components"] or {aggregate: package["usage"]}
        for name, usage in groups.items():
            properties = _cps_usage(package, usage)
            artifacts = [_artifact(package, usage, library) for library in usage["libs"]]
            if len(artifacts) == 1:
                components[name] = dict(artifacts[0], **properties)
            else:
                components[name] = dict(type="interface", **properties)
                for index, artifact in enumerate(artifacts):
                    artifact_name = _free_component("_artifact_{}_{}".format(name, index), used)
                    components[artifact_name] = artifact
                    components[name].setdefault("requires", []).append(":" + artifact_name)
        if package["components"]:
            components[aggregate] = {"type": "interface", "requires":
                                     [":" + name for name in package["components"]]}
        package["cps_components"] = components
    documents = {}
    for package in packages:
        components = package["cps_components"]
        requirements = {by_ref[str(other.ref.name)]["name"]: {"components": []}
                        for require, other in package["direct"]}
        groups = package["components"] or {package["aggregate"]: package["usage"]}
        for name, usage in groups.items():
            dependencies = _dependency_usage(package, usage, by_ref, requirements,
                                             flat=not package["components"])
            for field, values in dependencies.items():
                components[name][field] = _unique(components[name].get(field, []) + values)
            if "dyld_requires" in dependencies:
                for reference in components[name].get("requires", []):
                    artifact = components.get(reference.removeprefix(":"))
                    if artifact and artifact["type"] == "dylib":
                        artifact["dyld_requires"] = _unique(
                            artifact.get("dyld_requires", []) + dependencies["dyld_requires"])
        for requirement in requirements.values():
            requirement["components"] = _unique(requirement["components"])
            if not requirement["components"]:
                del requirement["components"]
        version = package["version"]
        document = {
            "name": package["name"], "cps_version": "0.13.0", "version": version,
            "version_schema": "simple" if re.fullmatch(r"[0-9]+(?:\.[0-9]+)*(?:[-+].*)?", version)
                              else "custom",
            "cps_path": "@prefix@/" + package["directory"] + "/cps",
            "components": components, "default_components": [package["aggregate"]],
        }
        if requirements:
            document["requires"] = requirements
        settings = package["settings"]
        if package["type"] != "header-library":
            platform = {}
            kernel = {"Windows": "windows", "Linux": "linux", "Macos": "darwin"}.get(
                settings["os"])
            isa = {"x86": "i686", "x86_64": "x86_64", "armv8": "aarch64"}.get(settings["arch"])
            if kernel:
                platform["kernel"] = kernel
            if isa:
                platform["isa"] = isa
            if settings["compiler"] == "msvc":
                platform.update(c_runtime_vendor="microsoft", cpp_runtime_vendor="microsoft")
            if platform:
                document["platform"] = platform
            if settings["build_type"]:
                document["configurations"] = [settings["build_type"]]
        documents[package["name"]] = document
    return documents


def _runtime_files(package):
    result = []
    for role in ("bin", "lib"):
        directory = package["root"] / role
        if not directory.is_dir():
            continue
        for path in sorted(directory.iterdir()):
            name = path.name
            if path.is_file() and (name.lower().endswith(".dll")
                    or re.search(r"\.so(?:\.\d+)+$|\.\d+\.dylib$", name)
                    or (name.endswith((".so", ".dylib")) and not path.is_symlink())):
                result.append("{}/{}/{}".format(package["directory"], role, name))
    return result


def _jam_token(value):
    value = str(value)
    if re.fullmatch(r"[A-Za-z0-9_./+,-]+", value):
        return value
    value = value.replace("\\", "\\\\").replace('"', '\\"')
    value = value.replace("$", "$(prebuilt.LITERAL_DOLLAR)")
    return '"' + value + '"'


def _jam_document(prebuilt_id, packages):
    lines = ["prebuilt.VERSION = 1 ;", "prebuilt.ID = {} ;".format(_jam_token(prebuilt_id)),
             "prebuilt.PACKAGES = {} ;".format(" ".join(package["directory"] for package in packages)),
             'prebuilt.LITERAL_DOLLAR = "$" ;', ""]
    for package in packages:
        directory = package["directory"]
        usage = package["usage"]
        fields = {
            "LIBS": usage["libs"], "DEPENDS": package["depends"],
            "LINKDEPENDS": package["linkdepends"], "SYSLIBS": usage["syslibs"],
            "FRAMEWORKS": usage["frameworks"], "LINKFLAGS": usage["linkflags"],
            "DEFINES": usage["defines"],
            "INCLUDES": [directory + "/" + path for path in usage["includedirs"] if path != "include"],
            "LIBDIR": [directory + "/" + path for path in usage["libdirs"] if path != "lib"],
            "RUNTIME": _runtime_files(package), "VERSION": [package["version"]],
        }
        for field, values in fields.items():
            if values or field == "LINKDEPENDS":
                lines.append("prebuilt.{}.{} = {} ;".format(
                    directory, field, " ".join(_jam_token(value) for value in values)))
        lines.append("")
    return "\n".join(lines)


def deploy(graph, output_folder, **kwargs):
    prebuilt_id = os.environ.get("PREBUILT_ID", "").strip()
    if not prebuilt_id:
        raise RuntimeError("PREBUILT_ID is required")
    output = Path(os.path.abspath(output_folder))
    if output.is_symlink() or (output.exists() and (
            not output.is_dir() or any(output.iterdir()))):
        raise RuntimeError("Deployer requires an empty output directory: {}".format(output))
    names = _bundle_names()
    packages = _collect(graph, names)
    for package in packages:
        if output == package["root"] or package["root"] in output.parents:
            raise RuntimeError("Output directory is inside a source package: {}".format(output))
    documents = _cps_documents(packages)
    jam = _jam_document(prebuilt_id, packages)
    output.mkdir(parents=True, exist_ok=True)
    for package in packages:
        _copy_package(package, output)
    for name, document in documents.items():
        directory = output / name / "cps"
        directory.mkdir(parents=True, exist_ok=True)
        (directory / (name + ".cps")).write_text(
            json.dumps(document, indent=2, ensure_ascii=True) + "\n", encoding="utf-8")
    (output / "prebuilt.jam").write_text(jam, encoding="utf-8")
    meta = output / "meta"
    meta.mkdir()
    (meta / "id").write_text(prebuilt_id + "\n", encoding="ascii")
    (meta / "format").write_text("1\n", encoding="ascii")