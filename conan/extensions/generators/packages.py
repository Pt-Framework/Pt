import os
from pathlib import Path as _Path
import re
import shutil
import subprocess


from conan.errors import ConanException as _ConanException


LIBRARY_TYPES = ("shared-library", "static-library", "header-library", "library")


def _unique(values):
    return list(dict.fromkeys(values))


def _export_names(defaults, overrides):
    unknown = set(overrides) - defaults.keys()
    if unknown:
        raise _ConanException("Name mappings reference unknown packages: {}".format(
            ", ".join(sorted(str(name) for name in unknown))))
    result = dict(defaults)
    result.update(overrides)
    used = set()
    reserved = {"CON", "PRN", "AUX", "NUL",
                *("COM" + str(index) for index in range(1, 10)),
                *("LPT" + str(index) for index in range(1, 10))}
    for name in result.values():
        if (not isinstance(name, str)
                or not re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_+.-]*", name)
                or name.endswith(".") or name.split(".")[0].upper() in reserved
                or name.casefold() in used):
            raise _ConanException("Invalid or duplicate export package name: {}".format(name))
        used.add(name.casefold())
    return result


def _free_component(name, used):
    candidate = name
    index = 1
    while candidate in used:
        candidate = "{}_{}".format(name, index)
        index += 1
    used.add(candidate)
    return candidate


def _unique_paths(paths):
    result = []
    seen = set()
    for path in paths:
        resolved = path.resolve(strict=True)
        if resolved not in seen:
            seen.add(resolved)
            result.append(path)
    return result


def _package_type(dep):
    value = dep.package_type
    value = getattr(value, "value", str(value))
    if value == "library":
        shared = dep.options.get_safe("shared")
        if shared is not None:
            return "shared-library" if bool(shared) else "static-library"
    return value


def _setting(dep, name):
    value = dep.settings.get_safe(name)
    return str(value) if value is not None else ""


def _relative(path, root):
    path = _Path(path)
    if not path.is_absolute():
        path = root / path
    path = _Path(os.path.abspath(path))
    try:
        relative = path.relative_to(root)
        path.resolve(strict=True).relative_to(root.resolve(strict=True))
    except (ValueError, OSError, RuntimeError) as error:
        raise _ConanException("Missing or outside-bundle path: {}".format(path)) from error
    return relative.as_posix()


def _directories(cpp, field, root, bundle, required=False):
    result = []
    for directory in getattr(cpp, field, None) or []:
        path = _Path(directory)
        if not path.is_absolute():
            path = root / path
        if not path.exists() and not required:
            continue
        relative = _relative(path, bundle)
        if not path.is_dir():
            raise _ConanException("Expected package directory: {}".format(path))
        result.append(relative)
    return _unique(result)


def _usage(cpp, root, bundle):
    libs = list(cpp.libs or [])
    return {
        "libs": libs,
        "includedirs": _directories(cpp, "includedirs", root, bundle, required=True),
        "libdirs": _directories(cpp, "libdirs", root, bundle, required=bool(libs)),
        "bindirs": _directories(cpp, "bindirs", root, bundle),
        "defines": list(cpp.defines or []),
        "syslibs": list(cpp.system_libs or []),
        "frameworks": list(cpp.frameworks or []),
        "frameworkdirs": _directories(cpp, "frameworkdirs", root, bundle),
        "cflags": list(cpp.cflags or []),
        "cxxflags": list(cpp.cxxflags or []),
        "sharedlinkflags": list(cpp.sharedlinkflags or []),
        "exelinkflags": list(cpp.exelinkflags or []),
        "objects": list(cpp.objects or []),
        "sources": list(getattr(cpp, "sources", None) or []),
        "requires": list(cpp.requires or []),
    }


def _validate_tokens(package, usage):
    for field in ("libs", "syslibs", "frameworks"):
        for value in usage[field]:
            if not value or re.search(r"[/\\:\s]", value):
                raise _ConanException("Expected a symbolic {} name in {}: {}".format(
                    field, package["name"], value))
    for field in ("defines", "sharedlinkflags", "exelinkflags"):
        for value in usage[field]:
            windows_flag = (field != "defines" and package["settings"]["os"] == "Windows"
                            and re.fullmatch(r"/[A-Za-z][A-Za-z0-9_-]*(?::[^/\\]*)?", value))
            if (re.search(r"[A-Za-z]:[/\\]|\\\\", value)
                    or (not windows_flag and re.search(r"""(?:^|[=,'" ])/\S*""", value))):
                raise _ConanException("Cannot relocate opaque {} token in {}: {}".format(
                    field, package["name"], value))


def _direct_host(dep):
    return [(require, other) for require, other in dep.dependencies.direct_host.items()
            if not getattr(require, "build", False)
            and not getattr(require, "test", False)]


def _exports_link(dep, require, other):
    libs = getattr(require, "libs", False)
    headers = getattr(require, "headers", False)
    if not libs and not (_package_type(other) == "header-library" and headers):
        return False
    transitive = getattr(require, "transitive_libs", None)
    if transitive is None:
        transitive = _package_type(dep) in ("static-library", "header-library")
    return bool(transitive)


def _collect(conanfile, bundle):
    packages = []
    names = set()
    for require, dep in conanfile.dependencies.host.items():
        if getattr(require, "build", False) or getattr(require, "test", False):
            continue
        name = str(dep.ref.name)
        if not re.fullmatch(r"[a-z0-9_][a-z0-9_+.-]*", name) or name in names:
            raise _ConanException("Invalid or duplicate bundle package name: {}".format(name))
        names.add(name)
        package_folder = getattr(dep, "package_folder", None)
        if not package_folder or not _Path(package_folder).is_dir():
            raise _ConanException("Missing host binary for {}; disable skip_binaries".format(
                dep.ref))
        package_type = _package_type(dep)
        if package_type not in LIBRARY_TYPES:
            raise _ConanException("Unsupported host package type {}: {}".format(package_type, name))
        root = _Path(os.path.abspath(package_folder))
        _relative(root, bundle)
        _validate_links(root, bundle)
        cpp = dep.cpp_info
        components = {str(component): _usage(info, root, bundle)
                      for component, info in cpp.components.items()}
        aggregate = cpp.aggregated_components() if cpp.components else cpp
        settings = {key: _setting(dep, key) for key in
                    ("os", "arch", "build_type", "compiler")}
        packages.append({
            "ref_name": name, "name": name,
            "root": root, "bundle": bundle, "dep": dep, "version": str(dep.ref.version),
            "type": package_type, "settings": settings,
            "usage": _usage(aggregate, root, bundle), "components": components,
            "direct": _direct_host(dep),
        })
    if not packages:
        raise _ConanException("Generator received no host library packages")
    packages.sort(key=lambda package: package["name"])
    by_ref = {package["ref_name"]: package for package in packages}
    for package in packages:
        for usage in [package["usage"]] + list(package["components"].values()):
            _validate_tokens(package, usage)
        for require, other in package["direct"]:
            if str(other.ref.name) not in by_ref:
                raise _ConanException("Missing dependency {} of {}".format(
                    other.ref, package["name"]))
    return packages


def _validate_links(root, bundle):
    for directory, children, files in os.walk(root, followlinks=False):
        for name in children + files:
            source = _Path(directory) / name
            if source.is_symlink():
                _relative(source, bundle)
                if os.path.isabs(os.readlink(source)):
                    raise _ConanException("Bundle contains an absolute symlink: {}".format(source))
                if source.is_dir() and source.parent.resolve().is_relative_to(source.resolve()):
                    raise _ConanException("Recursive package directory symlink: {}".format(source))


def _find_library(package, usage, library, suffixes):
    root = package["bundle"]
    for suffix in suffixes:
        candidates = []
        for directory in usage["libdirs"]:
            for stem in _unique([library, "lib" + library]):
                path = root / directory / (stem + suffix)
                if path.is_file():
                    candidates.append(path)
        candidates = _unique_paths(candidates)
        if len(candidates) > 1:
            raise _ConanException("Ambiguous library {} in {}: {}".format(
                library, package["name"], candidates))
        if candidates:
            return candidates[0]
    raise _ConanException("Missing library {} in {} ({})".format(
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
        raise _ConanException("DLL name differs from {}. Run Conan in an MSVC developer "
                            "environment (dumpbin), or provide objdump.".format(import_library))
    result = subprocess.run(command, capture_output=True, text=True, errors="replace", check=True)
    names = _unique(name.casefold() for name in re.findall(pattern, result.stdout))
    if len(names) != 1:
        raise _ConanException("Cannot uniquely resolve DLL from {}: {}".format(
            import_library, names))
    return names[0]


def _windows_dll(package, usage, library, import_library):
    candidates = []
    for directory in _unique(usage["bindirs"] + usage["libdirs"]):
        path = package["bundle"] / directory
        if path.is_dir():
            candidates.extend(child for child in path.iterdir()
                              if child.is_file() and child.suffix.casefold() == ".dll")
    candidates = _unique(candidates)
    names = {(library + ".dll").casefold(), ("lib" + library + ".dll").casefold()}
    matches = [path for path in candidates if path.name.casefold() in names]
    if not matches:
        dll_name = _import_dll(import_library)
        matches = [path for path in candidates if path.name.casefold() == dll_name]
    matches = _unique_paths(matches)
    if len(matches) != 1:
        raise _ConanException("Missing or ambiguous DLL for {} in {}: {}".format(
            library, package["name"], matches))
    return matches[0]


def _library_paths(package, usage, library):
    if not library or any(character in library for character in "/\\:"):
        raise _ConanException("Expected a library name, not a path: {}".format(library))
    system = package["settings"]["os"]
    shared = package["type"] == "shared-library"
    if package["type"] == "header-library":
        raise _ConanException("Header-only package declares a library: {}".format(package["name"]))
    if package["type"] == "library":
        raise _ConanException(
            "Package {} must declare shared/static type or the shared option".format(
                package["name"]))
    if system == "Windows":
        suffixes = [".lib", ".dll.a"] if shared else [".lib", ".a"]
    elif shared:
        suffixes = [".dylib"] if system in ("Macos", "iOS", "tvOS", "watchOS") else [".so"]
    else:
        suffixes = [".a"]
    link = _find_library(package, usage, library, suffixes)
    runtime = (_windows_dll(package, usage, library, link)
               if shared and system == "Windows" else link)
    _relative(link, package["bundle"])
    _relative(runtime, package["bundle"])
    return link, runtime