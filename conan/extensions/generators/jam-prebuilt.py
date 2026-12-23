"""Package metadata for the Pt jam build system and for CPS consumers.

One model of the host packages, built from cpp_info and the requirement
traits, feeds three renderers:

- packages.jam: package.jam variables with absolute paths. Pass it to
  jam configure with --include=<generators folder>/packages.jam.
- prebuilt.jam and meta/*: a relocatable jam prebuilt bundle. Written when
  user.jam_prebuilt:root names the bundle root (the deployer folder).
- <package>/cps/<name>.cps: CPS documents, written together with the bundle.

Configuration (all optional, set with -c):

  user.jam_prebuilt:root     bundle root directory, enables bundle output
  user.jam_prebuilt:id       bundle identity, required with root
  user.jam_prebuilt:version  bundle release version, required with root
  user.jam_prebuilt:names    mapping of Conan package names to export names

Only underscore-prefixed names are defined besides the generator class,
because Conan registers every public class of this file as a generator.
"""

import json
import os
import re
import struct
from pathlib import Path as _Path

from conan.errors import ConanException as _ConanException


_SHARED = "shared-library"
_STATIC = "static-library"
_HEADER = "header-library"
_PACKAGE_TYPES = (_SHARED, _STATIC, _HEADER, "library")

_PACKAGE_NAME = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_+-]*")
_COMPONENT_NAME = re.compile(r"[A-Za-z0-9_+-]+")
_IDENTITY = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_+.-]*")
_JAM_BARE = re.compile(r"[A-Za-z0-9_./+,-]+")
_JAM_KEYWORDS = frozenset((
    "actions", "bind", "break", "case", "class", "continue", "default", "else",
    "existing", "for", "if", "ignore", "in", "include", "local", "module", "on",
    "piecemeal", "quietly", "return", "rule", "switch", "together", "updated",
    "while"))
_ABSOLUTE_IN_FLAG = re.compile(r"[A-Za-z]:[/\\]|\\\\")

_CPS_VERSION = "0.13.0"


class _Component:
    """One component of a package; requirement targets are (package, name)."""

    def __init__(self, package, name, kind):
        self.package = package
        self.name = name
        self.type = kind
        self.public = True
        self.location = None
        self.link_location = None
        self.includes = []
        self.defines = []
        self.cflags = []
        self.linkflags = []
        self.syslibs = []
        self.frameworks = []
        self.requires = []
        self.compile_requires = []
        self.link_requires = []
        self.dyld_requires = []

    def jam_name(self):
        return _jam_name(self.package.name, self.name)


class _Package:
    def __init__(self, conan_name, name, dep, folder, kind):
        self.conan_name = conan_name
        self.name = name
        self.dep = dep
        self.folder = folder
        self.type = kind
        self.version = str(dep.ref.version)
        self.settings = {key: _setting(dep, key)
                         for key in ("os", "arch", "build_type", "compiler")}
        self.flat = True
        self.components = {}
        self.sources = []
        self.direct = {}

    def public(self):
        return [name for name, component in self.components.items() if component.public]


def _jam_name(package, component):
    return package if component == package else "{}.{}".format(package, component)


def _setting(dep, name):
    value = dep.settings.get_safe(name)
    return str(value) if value is not None else ""


def _unique(values):
    return list(dict.fromkeys(values))


def _package_type(dep):
    value = getattr(dep.package_type, "value", str(dep.package_type))
    if value == "library":
        shared = dep.options.get_safe("shared")
        if shared is not None:
            return _SHARED if bool(shared) else _STATIC
    return value


def _absolute(path, folder):
    path = _Path(path)
    if not path.is_absolute():
        path = folder / path
    return _Path(os.path.abspath(path))


def _directories(values, folder, existing):
    result = []
    for value in values or []:
        path = _absolute(value, folder)
        if path.is_dir() or not existing:
            result.append(path)
    return _unique(result)


def _find(directories, names):
    for name in names:
        wanted = name.casefold()
        for directory in directories:
            if directory.is_dir():
                for entry in sorted(directory.iterdir()):
                    if entry.is_file() and entry.name.casefold() == wanted:
                        return entry
    return None


def _dll_names(import_library):
    data = import_library.read_bytes()
    pattern = rb"\x00([A-Za-z0-9_.+\-]{1,100}\.dll)\x00"
    return {name.decode("ascii").casefold() for name in re.findall(pattern, data, re.I)}


def _windows_dll(package, library, link, directories):
    candidates = []
    for directory in directories:
        if directory.is_dir():
            candidates += [entry for entry in sorted(directory.iterdir())
                           if entry.is_file() and entry.suffix.casefold() == ".dll"]
    names = {(library + ".dll").casefold(), ("lib" + library + ".dll").casefold()}
    matches = [path for path in candidates if path.name.casefold() in names]
    if not matches and link is not None:
        imported = _dll_names(link)
        matches = [path for path in candidates if path.name.casefold() in imported]
    if len(matches) != 1:
        raise _ConanException("Missing or ambiguous DLL for {} in {}: {}".format(
            library, package.conan_name, [str(path) for path in matches]))
    return matches[0]


def _macho_install_name(path):
    """Returns the install name (LC_ID_DYLIB) of a Mach-O library, or None."""
    data = path.read_bytes()
    base = 0
    if struct.unpack(">I", data[:4])[0] == 0xCAFEBABE:
        # Universal file: use the first slice.
        if struct.unpack(">I", data[4:8])[0] == 0:
            return None
        base = struct.unpack(">I", data[16:20])[0]
    magic = struct.unpack("<I", data[base:base + 4])[0]
    if magic == 0xFEEDFACF:
        position = base + 32
    elif magic == 0xFEEDFACE:
        position = base + 28
    else:
        return None
    count = struct.unpack("<I", data[base + 16:base + 20])[0]
    for _ in range(count):
        command, size = struct.unpack("<II", data[position:position + 8])
        if command == 0xD:
            offset = struct.unpack("<I", data[position + 8:position + 12])[0]
            name = data[position + offset:position + size].split(b"\0")[0]
            return name.decode("utf-8", "replace")
        position += size
    return None


def _locate(package, library, libdirs, bindirs):
    """Returns (location, link_location) of one library of a package."""
    system = package.settings["os"]
    shared = package.type == _SHARED
    if system == "Windows":
        names = [library + ".lib", "lib" + library + ".lib"]
        if shared:
            link = _find(libdirs + bindirs, names + [library + ".dll.a",
                                                     "lib" + library + ".dll.a"])
            return _windows_dll(package, library, link, bindirs + libdirs), link
        found = _find(libdirs, names + ["lib" + library + ".a", library + ".a"])
        return found, None
    if shared:
        suffix = ".dylib" if system in ("Macos", "iOS", "tvOS", "watchOS") else ".so"
    else:
        suffix = ".a"
    found = _find(libdirs, ["lib" + library + suffix, library + suffix])
    if shared and suffix == ".dylib" and found is not None:
        # Consumers load the library by its install name. The unversioned file
        # is only the link-time name, usually a symlink.
        install_name = _macho_install_name(found)
        if install_name and _Path(install_name).name != found.name:
            runtime = _find(libdirs + bindirs, [_Path(install_name).name])
            if runtime is None:
                raise _ConanException("Missing {} (install name of {}) in {}".format(
                    install_name, found.name, package.conan_name))
            return runtime, found
    return found, None


def _free_name(name, used):
    name = re.sub(r"[^A-Za-z0-9_+-]", "_", name)
    candidate = name
    index = 1
    while candidate in used:
        candidate = "{}_{}".format(name, index)
        index += 1
    return candidate


def _build_components(package):
    """Creates the components with their artifacts and usage properties."""
    cpp = package.dep.cpp_info
    if cpp.components:
        package.flat = False
        sources = [(str(name), info) for name, info in cpp.components.items()]
    else:
        sources = [(package.conan_name, cpp)]

    if package.flat:
        names = {package.conan_name: package.name}
    else:
        names = {name: name for name, info in sources}
    for name in names.values():
        if not _COMPONENT_NAME.fullmatch(name):
            raise _ConanException("Invalid component name in {}: {}".format(
                package.conan_name, name))

    shared = package.type == _SHARED
    for source, info in sources:
        name = names[source]
        libs = list(info.libs or [])
        if libs and package.type == _HEADER:
            raise _ConanException("Header-only package declares libraries: " + package.conan_name)
        libdirs = _directories(info.libdirs, package.folder, existing=True)
        bindirs = _directories(info.bindirs, package.folder, existing=True)

        kind = "interface"
        if len(libs) == 1:
            kind = "dylib" if shared else "archive"
        component = _Component(package, name, kind)
        package.components[name] = component
        package.sources.append((source, info, component))

        component.includes = _directories(info.includedirs, package.folder, existing=True)
        component.defines = list(info.defines or [])
        component.cflags = list(info.cflags or []) + list(info.cxxflags or [])
        component.linkflags = list((info.sharedlinkflags if shared else info.exelinkflags) or [])
        component.syslibs = list(info.system_libs or [])
        component.frameworks = list(info.frameworks or [])

        for library in libs:
            if not library or re.search(r"[/\\:\s]", library):
                raise _ConanException("Expected a library name in {}: {}".format(
                    package.conan_name, library))
            location, link = _locate(package, library, libdirs, bindirs)
            if location is None:
                raise _ConanException("Missing library {} of {} in {}".format(
                    library, package.conan_name, [str(path) for path in libdirs + bindirs]))
            if len(libs) == 1:
                target = component
            else:
                label = library if name == package.name else "{}_{}".format(name, library)
                artifact_name = _free_name(label, set(package.components) | {package.name})
                target = _Component(package, artifact_name, "dylib" if shared else "archive")
                target.public = False
                package.components[artifact_name] = target
                component.requires.append((package.name, artifact_name))
            target.location = location
            target.link_location = link


def _exports_link(consumer, require, other):
    libs = getattr(require, "libs", False)
    headers = getattr(require, "headers", False)
    if not libs and not (other.type == _HEADER and headers):
        return False
    transitive = getattr(require, "transitive_libs", None)
    if transitive is None:
        transitive = consumer.type in (_STATIC, _HEADER)
    return bool(transitive)


def _edge_fields(consumer, require, other):
    """Classifies one requirement edge as (compile, link, runtime)."""
    transitive_headers = getattr(require, "transitive_headers", None)
    if transitive_headers is None:
        transitive_headers = consumer.type in (_STATIC, _HEADER)
    compile_usage = bool(getattr(require, "headers", False) and transitive_headers)
    link_usage = _exports_link(consumer, require, other)
    runtime_usage = (other.type == _SHARED and not link_usage
                     and bool(getattr(require, "libs", False) or getattr(require, "run", False)))
    return compile_usage, link_usage, runtime_usage


def _resolve_references(package, info, packages):
    """Splits Conan component requirements into local names and targets."""
    local = []
    remote = {}
    for reference in list(info.requires or []):
        if "::" not in reference:
            name = reference.removeprefix(":")
            if name not in package.components:
                raise _ConanException("Unknown local component in {}: {}".format(
                    package.conan_name, reference))
            local.append(name)
            continue
        other_name, other_component = reference.split("::", 1)
        other = packages.get(other_name)
        if other is None or other_name not in package.direct:
            raise _ConanException("Unknown or indirect component requirement in {}: {}".format(
                package.conan_name, reference))
        if other.flat and other_component == other_name:
            targets = other.public()
        elif other_component in other.components and other.components[other_component].public:
            targets = [other_component]
        else:
            raise _ConanException("Unknown component requirement in {}: {}".format(
                package.conan_name, reference))
        remote.setdefault(other_name, []).extend(targets)
    return local, remote


def _link_components(package, packages):
    for source, info, component in package.sources:
        local, remote = _resolve_references(package, info, packages)
        component.requires += [(package.name, name) for name in local]
        for other_name, (require, other) in package.direct.items():
            targets = remote.get(other_name)
            if targets is None:
                targets = other.public() if package.flat else []
            targets = [(other.name, name) for name in _unique(targets)]
            if not targets:
                continue
            compile_usage, link_usage, runtime_usage = _edge_fields(package, require, other)
            if compile_usage and link_usage:
                component.requires += targets
            elif compile_usage:
                component.compile_requires += targets
            elif link_usage:
                component.link_requires += targets
            if runtime_usage:
                holders = [package.components[target[1]] for target in component.requires
                           if target[0] == package.name
                           and package.components[target[1]].type == "dylib"
                           and not package.components[target[1]].public]
                for holder in holders or [component]:
                    holder.dyld_requires += targets


def _collect(conanfile, names, strict):
    packages = {}
    for require, dep in conanfile.dependencies.host.items():
        if getattr(require, "build", False) or getattr(require, "test", False):
            continue
        conan_name = str(dep.ref.name)
        folder = getattr(dep, "package_folder", None)
        if not folder or not _Path(folder).is_dir():
            if strict:
                raise _ConanException("Missing host binary for {}; set "
                                      "tools.graph:skip_binaries=False".format(dep.ref))
            conanfile.output.warning("No package folder for {}, skipped".format(dep.ref))
            continue
        kind = _package_type(dep)
        if kind not in _PACKAGE_TYPES:
            raise _ConanException("Unsupported host package type {}: {}".format(kind, dep.ref))
        name = names.get(conan_name, conan_name)
        if not isinstance(name, str) or not _PACKAGE_NAME.fullmatch(name):
            raise _ConanException("Invalid export package name: {}".format(name))
        packages[conan_name] = _Package(conan_name, name, dep,
                                        _Path(os.path.abspath(folder)), kind)

    unknown = set(names) - set(packages)
    if unknown:
        raise _ConanException("Name mappings reference unknown packages: "
                              + ", ".join(sorted(unknown)))
    exported = [package.name.casefold() for package in packages.values()]
    if len(exported) != len(set(exported)):
        raise _ConanException("Duplicate export package names: " + ", ".join(sorted(exported)))
    if not packages:
        raise _ConanException("Generator received no host library packages")

    for package in packages.values():
        _build_components(package)
        for require, other in package.dep.dependencies.direct_host.items():
            if getattr(require, "build", False) or getattr(require, "test", False):
                continue
            if str(other.ref.name) in packages:
                package.direct[str(other.ref.name)] = (require, packages[str(other.ref.name)])
    for package in packages.values():
        _link_components(package, packages)
    return sorted(packages.values(), key=lambda package: package.name)


#############################################################################
# Paths and Jam rendering
#############################################################################

def _path_text(path, root):
    """Absolute native path without root, otherwise relative posix path.

    Native separators matter for jam: the Windows copy command reads a slash
    in a source path as a switch.
    """
    path = _Path(os.path.abspath(path))
    if root is None:
        return str(path)
    try:
        relative = _Path(os.path.relpath(path, root))
    except ValueError as error:
        raise _ConanException("Path outside bundle: {}".format(path)) from error
    if relative.is_absolute() or ".." in relative.parts:
        raise _ConanException("Path outside bundle: {}".format(path))
    return relative.as_posix()


def _jam_token(value):
    value = str(value)
    if any(ord(character) < 32 for character in value):
        raise _ConanException("Jam metadata contains a control character: " + repr(value))
    if "$(" in value:
        raise _ConanException("Jam metadata contains a variable reference: " + repr(value))
    if _JAM_BARE.fullmatch(value) and value not in _JAM_KEYWORDS:
        return value
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def _jam_assign(variable, values, operator="="):
    head = "{} {} ".format(variable, operator)
    indent = " " * len(head)
    lines = []
    line = head
    first = True
    for token in (_jam_token(value) for value in values):
        if first:
            line += token
            first = False
        elif len(line) + 1 + len(token) > 78:
            lines.append(line)
            line = indent + token
        else:
            line += " " + token
    lines.append(line + " ;")
    return lines


def _link_flags(component, compiler):
    flags = list(component.linkflags)
    for library in component.syslibs:
        if compiler == "msvc":
            name = library if library.casefold().endswith(".lib") else library + ".lib"
            flags.append("/DEFAULTLIB:" + name)
        else:
            flags.append("-l" + library)
    for framework in component.frameworks:
        flags += ["-framework", framework]
    return flags


def _jam_properties(component, root):
    def paths(values):
        return [_path_text(value, root) for value in values]

    def names(targets):
        return _unique(_jam_name(package, name) for package, name in targets)

    requires = (component.requires + component.compile_requires + component.link_requires)
    compiler = component.package.settings["compiler"]
    properties = [
        ("TYPE", [component.type]),
        ("INCLUDES", paths(component.includes)),
        ("DEFINITIONS", component.defines),
        ("COMPILE_FLAGS", component.cflags),
        ("LOCATION", paths([component.location]) if component.location else []),
        ("LINK_LOCATION", paths([component.link_location]) if component.link_location else []),
        ("REQUIRES", names(requires)),
        ("DYLD_REQUIRES", names(component.dyld_requires)),
        ("LINK_FLAGS", _link_flags(component, compiler)),
    ]
    if root is not None:
        for flag in component.linkflags + component.cflags + component.defines:
            if _ABSOLUTE_IN_FLAG.search(flag):
                raise _ConanException("Cannot relocate flag of {}: {}".format(
                    component.jam_name(), flag))
    return [(field, values) for field, values in properties if values]


def _jam_package(package, root, prefix, operator):
    lines = _jam_assign(prefix + package.name + ".VERSION", [package.version], operator)
    lines += _jam_assign(prefix + package.name + ".COMPONENTS",
                         list(package.components), operator)
    depends = _unique(other.name for require, other in package.direct.values())
    if depends:
        lines += _jam_assign(prefix + package.name + ".DEPENDS", depends, operator)
    for component in package.components.values():
        for field, values in _jam_properties(component, root):
            lines += _jam_assign("{}{}.{}".format(prefix, component.jam_name(), field),
                                 values, operator)
    return lines + [""]


def _packages_jam(packages):
    lines = ["# Generated by the Conan JamPrebuilt generator. Do not edit.",
             "# Absolute paths, ?= keeps -s and Jamlocal overrides.", ""]
    for package in packages:
        lines += _jam_package(package, None, "", "?=")
    return "\n".join(lines)


def _prebuilt_jam(packages, identity, folders):
    lines = ["prebuilt.ID = {} ;".format(_jam_token(identity)),
             "prebuilt.PACKAGES = {} ;".format(
                 " ".join(_jam_token(package.name) for package in packages)),
             ""]
    for package in packages:
        lines += _jam_package(package, folders["root"], "prebuilt.", "=")
    return "\n".join(lines)


#############################################################################
# CPS rendering
#############################################################################

def _cps_definitions(values):
    definitions = {}
    for definition in values:
        name, separator, value = definition.partition("=")
        value = value if separator else None
        if name in definitions and definitions[name] != value:
            raise _ConanException("Conflicting compile definition: {}".format(name))
        definitions[name] = value
    return {"*": definitions} if definitions else {}


def _cps_target(component, target):
    package, name = target
    return ":" + name if package == component.package.name else "{}:{}".format(package, name)


def _cps_component(component, root):
    def prefixed(path):
        relative = _path_text(path, root)
        return "@prefix@" if relative == "." else "@prefix@/" + relative

    entry = {"type": component.type}
    configuration = component.package.settings["build_type"]
    artifact = {}
    if component.location:
        artifact["location"] = prefixed(component.location)
    if component.link_location:
        artifact["link_location"] = prefixed(component.link_location)
    if artifact and configuration:
        entry["configurations"] = {configuration: artifact}
    else:
        entry.update(artifact)
    if component.type == "archive":
        entry["link_languages"] = ["cpp"]

    properties = {
        "includes": [prefixed(path) for path in component.includes],
        "definitions": _cps_definitions(component.defines),
        "compile_flags": component.cflags,
        "link_flags": component.linkflags + [flag for framework in component.frameworks
                                             for flag in ("-framework", framework)],
        "link_libraries": component.syslibs,
    }
    for field in ("requires", "compile_requires", "link_requires", "dyld_requires"):
        values = _unique(_cps_target(component, target) for target in getattr(component, field))
        if values:
            properties[field] = values
    entry.update({key: value for key, value in properties.items() if value})
    return entry


def _cps_document(package, folders):
    root = folders["root"]
    directory = _path_text(package.folder, root)
    requirements = {other.name: [] for require, other in package.direct.values()}
    components = {}
    for name, component in package.components.items():
        components[name] = _cps_component(component, root)
        for field in ("requires", "compile_requires", "link_requires", "dyld_requires"):
            for other_package, other_name in getattr(component, field):
                if other_package != package.name:
                    requirements.setdefault(other_package, []).append(other_name)

    version = package.version
    document = {
        "name": package.name,
        "cps_version": _CPS_VERSION,
        "version": version,
        "version_schema": ("simple" if re.fullmatch(r"[0-9]+(?:\.[0-9]+)*(?:[-+].*)?", version)
                           else "custom"),
        "cps_path": "@prefix@/{}/cps".format(directory),
        "components": components,
        "default_components": package.public(),
    }
    if requirements:
        document["requires"] = {
            name: ({"components": _unique(values)} if values else {})
            for name, values in sorted(requirements.items())}

    settings = package.settings
    if package.type != _HEADER:
        platform = {}
        kernel = {"Windows": "windows", "Linux": "linux", "Macos": "darwin"}.get(settings["os"])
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
    return document


#############################################################################
# Output
#############################################################################

def _write(path, text):
    path = _Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = path.with_name(path.name + ".tmp")
    with open(temporary, "w", encoding="utf-8", newline="\n") as handle:
        handle.write(text)
    os.replace(temporary, path)


def _conf(conanfile, name, kind=str, default=None):
    return conanfile.conf.get("user.jam_prebuilt:" + name, default=default, check_type=kind)


def _bundle_root(conanfile, value):
    if "\n" in value or "\r" in value or not value.strip():
        raise _ConanException("user.jam_prebuilt:root must be one nonempty line")
    root = _Path(value)
    if not root.is_absolute() or not root.is_dir():
        raise _ConanException("user.jam_prebuilt:root must be an existing absolute directory")
    return _Path(os.path.abspath(root))


class JamPrebuilt:
    def __init__(self, conanfile):
        self._conanfile = conanfile

    def generate(self):
        conanfile = self._conanfile
        names = _conf(conanfile, "names", dict, {})
        root_value = _conf(conanfile, "root")

        if root_value is None:
            packages = _collect(conanfile, names, strict=False)
            _write(_Path(conanfile.generators_folder) / "packages.jam", _packages_jam(packages))
            return

        root = _bundle_root(conanfile, root_value)
        identity = _conf(conanfile, "id")
        version = _conf(conanfile, "version")
        for label, value in (("id", identity), ("version", version)):
            if not value or not _IDENTITY.fullmatch(value):
                raise _ConanException("user.jam_prebuilt:{} is required, got: {}".format(
                    label, value))

        packages = _collect(conanfile, names, strict=True)
        for package in packages:
            if package.folder == root or root not in package.folder.parents:
                raise _ConanException("Package {} is not inside the bundle root {}: {}".format(
                    package.conan_name, root, package.folder))

        folders = {"root": root}
        outputs = {
            root / "prebuilt.jam": _prebuilt_jam(packages, identity, folders),
            root / "meta" / "format": "1\n",
            root / "meta" / "id": identity + "\n",
            root / "meta" / "version": version + "\n",
        }
        for package in packages:
            document = json.dumps(_cps_document(package, folders), indent=2, ensure_ascii=True)
            outputs[package.folder / "cps" / (package.name + ".cps")] = document + "\n"
        for path, text in outputs.items():
            _write(path, text)
