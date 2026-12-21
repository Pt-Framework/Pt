import json
import os
from pathlib import Path as _Path
import re

from conan.errors import ConanException as _ConanException

from packages import (_collect, _export_names, _exports_link, _free_component,
                      _library_paths, _relative, _unique)


def _bundle_root(conanfile):
    value = conanfile.conf.get("user.cps:root", check_type=str)
    if not value or not value.strip() or "\n" in value or "\r" in value:
        raise _ConanException("user.cps:root is required and must be one line")
    root = _Path(value)
    if not root.is_absolute() or not root.is_dir() or root.is_symlink():
        raise _ConanException("user.cps:root must be an existing absolute bundle directory")
    return _Path(os.path.abspath(root))


def _prefix_path(package, path):
    path = _Path(path)
    if not path.is_absolute():
        path = package["bundle"] / path
    relative = _relative(path, package["bundle"])
    return "@prefix@" if relative == "." else "@prefix@/" + relative


def _artifact(package, usage, library):
    shared = package["type"] == "shared-library"
    link, runtime = _library_paths(package, usage, library)
    artifact = {"type": "dylib" if shared else "archive", "location": _prefix_path(package, link)}
    if shared and package["settings"]["os"] == "Windows":
        artifact["location"] = _prefix_path(package, runtime)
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
            raise _ConanException("Conflicting compile definition: {}".format(name))
        definitions[name] = value
    return {"*": definitions} if definitions else {}


def _cps_usage(package, usage):
    unsupported = [field for field in ("cflags", "cxxflags", "sharedlinkflags",
                                       "exelinkflags", "frameworks", "frameworkdirs",
                                       "objects", "sources")
                   if usage[field]]
    if unsupported:
        raise _ConanException("CPS export cannot losslessly represent {} from {}: {}".format(
            ", ".join(unsupported), package["name"],
            {field: usage[field] for field in unsupported}))
    properties = {
        "includes": [_prefix_path(package, directory) for directory in usage["includedirs"]],
        "definitions": _definitions(usage["defines"]),
        "link_libraries": usage["syslibs"],
    }
    return {key: value for key, value in properties.items() if value}


def _component_reference(package, reference, packages_by_ref, requirements):
    if "::" in reference:
        ref_name, component = reference.split("::", 1)
        if ref_name not in packages_by_ref:
            raise _ConanException("Unknown package component requirement: {}".format(reference))
        if ref_name not in {str(other.ref.name) for require, other in package["direct"]}:
            raise _ConanException("Non-direct package component requirement: {}".format(reference))
        other = packages_by_ref[ref_name]
        if not other["components"] and component == ref_name:
            component = other["aggregate"]
        if component not in other["cps_components"]:
            raise _ConanException("Unknown component requirement: {}".format(reference))
        requirements.setdefault(other["name"], {"components": []})["components"].append(component)
        return "{}:{}".format(other["name"], component)
    component = reference.removeprefix(":")
    if component not in package["components"]:
        raise _ConanException("Unknown local component in {}: {}".format(
            package["name"], component))
    return ":" + component


def _dependency_usage(package, usage, packages_by_ref, requirements, flat):
    fields = {"requires": [], "compile_requires": [], "link_requires": [], "dyld_requires": []}
    references = {}
    for reference in usage["requires"]:
        target = _component_reference(package, reference, packages_by_ref, requirements)
        if "::" in reference:
            ref_name = reference.split("::", 1)[0]
            references.setdefault(ref_name, []).append(target)
        else:
            fields["requires"].append(target)
    for require, other in package["direct"]:
        ref_name = str(other.ref.name)
        targets = references.get(ref_name, [])
        if not flat and not targets:
            continue
        dependency = packages_by_ref[ref_name]
        name = dependency["name"]
        targets = targets or ["{}:{}".format(name, dependency["aggregate"])]
        transitive_headers = getattr(require, "transitive_headers", None)
        if transitive_headers is None:
            transitive_headers = package["type"] in ("static-library", "header-library")
        compile_usage = bool(getattr(require, "headers", False) and transitive_headers)
        link_usage = _exports_link(package["dep"], require, other)
        if compile_usage or link_usage:
            field = ("requires" if compile_usage and link_usage else
                     "compile_requires" if compile_usage else "link_requires")
            fields[field].extend(targets)
        runtime_usage = (dependency["type"] == "shared-library" and not link_usage
                         and (getattr(require, "libs", False) or getattr(require, "run", False)))
        if runtime_usage:
            fields["dyld_requires"].extend(targets)
        if compile_usage or link_usage or runtime_usage:
            requirements.setdefault(name, {"components": []})["components"].extend(
                target.split(":", 1)[1] for target in targets)
    return {key: _unique(value) for key, value in fields.items() if value}


def _cps_documents(packages, overrides):
    names = _export_names({package["ref_name"]: package["ref_name"] for package in packages},
                          overrides)
    for package in packages:
        package["name"] = names[package["ref_name"]]
    by_ref = {package["ref_name"]: package for package in packages}
    for package in packages:
        used = set(package["components"])
        aggregate = _free_component("package", used)
        package["aggregate"] = aggregate
        components = {}
        artifact_components = {}
        groups = package["components"] or {aggregate: package["usage"]}
        for name, usage in groups.items():
            properties = _cps_usage(package, usage)
            artifacts = [_artifact(package, usage, library) for library in usage["libs"]]
            if len(artifacts) == 1:
                components[name] = dict(artifacts[0], **properties)
            else:
                components[name] = dict(type="interface", **properties)
                artifact_components[name] = []
                for index, artifact in enumerate(artifacts):
                    artifact_name = _free_component("_artifact_{}_{}".format(name, index), used)
                    components[artifact_name] = artifact
                    artifact_components[name].append(artifact_name)
                    components[name].setdefault("requires", []).append(":" + artifact_name)
        if package["components"]:
            components[aggregate] = {"type": "interface", "requires":
                                     [":" + name for name in package["components"]]}
        package["cps_components"] = components
        package["cps_artifacts"] = artifact_components
        if package["components"]:
            mapped = {reference.split("::", 1)[0]
                      for usage in package["components"].values()
                      for reference in usage["requires"] if "::" in reference}
            missing = {str(other.ref.name) for require, other in package["direct"]} - mapped
            if missing:
                raise _ConanException("Missing component requirements in {}: {}".format(
                    package["name"], ", ".join(sorted(missing))))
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
                for artifact_name in package["cps_artifacts"].get(name, []):
                    artifact = components[artifact_name]
                    if artifact["type"] == "dylib":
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
            "cps_path": _prefix_path(package, package["root"]) + "/cps",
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


class CpsSpecs:
    def __init__(self, conanfile):
        self._conanfile = conanfile

    def generate(self):
        root = _bundle_root(self._conanfile)
        packages = _collect(self._conanfile, root)
        names = self._conanfile.conf.get("user.cps:names", default={}, check_type=dict)
        documents = _cps_documents(packages, names)
        outputs = {}
        for package in packages:
            directory = package["root"] / "cps"
            if directory.is_symlink() or (directory.exists() and not directory.is_dir()):
                raise _ConanException("Invalid CPS output directory: " + str(directory))
            path = directory / (package["name"] + ".cps")
            if path.exists() or path.is_symlink():
                raise _ConanException("CPS output already exists: " + str(path))
            outputs[path] = json.dumps(documents[package["name"]], indent=2, ensure_ascii=True)
        for path, content in outputs.items():
            path.parent.mkdir(exist_ok=True)
            path.write_text(content + "\n", encoding="ascii")
