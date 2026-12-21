import os
from pathlib import Path as _Path
import re

from conan.errors import ConanException as _ConanException

from packages import _collect, _exports_link, _library_paths, _relative, _unique


def _configuration(conanfile, name):
    value = conanfile.conf.get("user.prebuilt:" + name, check_type=str)
    if not value or not value.strip() or "\n" in value or "\r" in value:
        raise _ConanException("user.prebuilt:{} is required and must be one line".format(name))
    return value


def _bundle_root(conanfile):
    root = _Path(_configuration(conanfile, "root"))
    if not root.is_absolute() or not root.is_dir() or root.is_symlink():
        raise _ConanException("user.prebuilt:root must be an existing absolute bundle directory")
    return _Path(os.path.abspath(root))


def _runtime_files(package):
    result = {"RUNTIME_BIN": [], "RUNTIME_LIB": []}
    usage = package["usage"]
    for library in usage["libs"]:
        link, runtime = _library_paths(package, usage, library)
        if package["type"] == "shared-library":
            aliases = [path for path in sorted(runtime.parent.iterdir())
                       if path.is_file() and path.resolve() == runtime.resolve()]
            for path in aliases:
                relative = _relative(path, package["bundle"])
                roles = []
                for role, field in (("RUNTIME_BIN", "bindirs"), ("RUNTIME_LIB", "libdirs")):
                    if any(path.is_relative_to(package["bundle"] / directory)
                           for directory in usage[field]):
                        roles.append(role)
                if len(roles) != 1:
                    raise _ConanException("Runtime file needs one directory role: {}".format(path))
                if relative not in result[roles[0]]:
                    result[roles[0]].append(relative)
    return result


def _jam_token(value):
    value = str(value)
    if any(ord(character) < 32 for character in value):
        raise _ConanException("Jam metadata contains a control character: " + repr(value))
    if "$(" in value:
        raise _ConanException("Jam metadata contains an unsupported variable reference: "
                              + repr(value))
    if re.fullmatch(r"[A-Za-z0-9_./+,-]+", value):
        return value
    value = value.replace("\\", "\\\\").replace('"', '\\"')
    return '"' + value + '"'


def _jam_document(prebuilt_id, packages):
    lines = ["prebuilt.VERSION = 1 ;", "prebuilt.ID = {} ;".format(_jam_token(prebuilt_id)),
             "prebuilt.PACKAGES = {} ;".format(" ".join(package["name"] for package in packages)),
             ""]
    for package in packages:
        name = package["name"]
        usage = package["usage"]
        unsupported = [field for field in ("cflags", "cxxflags", "frameworkdirs",
                                           "objects", "sources") if usage[field]]
        if unsupported:
            raise _ConanException("Jam export cannot represent {} from {}".format(
                ", ".join(unsupported), name))
        if usage["sharedlinkflags"] != usage["exelinkflags"]:
            raise _ConanException("Jam export needs common shared/executable link flags: " + name)
        fields = {
            "LIBS": usage["libs"],
            "DEPENDS": _unique(str(other.ref.name) for require, other in package["direct"]),
            "LINKDEPENDS": _unique(str(other.ref.name) for require, other in package["direct"]
                                   if _exports_link(package["dep"], require, other)),
            "SYSLIBS": usage["syslibs"],
            "FRAMEWORKS": usage["frameworks"], "LINKFLAGS": usage["sharedlinkflags"],
            "DEFINES": usage["defines"],
            "INCLUDES": usage["includedirs"], "LIBDIR": usage["libdirs"],
            "BINDIR": usage["bindirs"], "VERSION": [package["version"]],
        }
        fields.update(_runtime_files(package))
        for field, values in fields.items():
            if values or field == "LINKDEPENDS":
                lines.append("prebuilt.{}.{} = {} ;".format(
                    name, field, " ".join(_jam_token(value) for value in values)))
        lines.append("")
    return "\n".join(lines)


class JamPrebuiltInfo:
    def __init__(self, conanfile):
        self._conanfile = conanfile

    def generate(self):
        root = _bundle_root(self._conanfile)
        identity = _configuration(self._conanfile, "id")
        version = _configuration(self._conanfile, "version")
        if not re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_+.-]*", identity):
            raise _ConanException("Invalid prebuilt bundle identity: " + identity)
        if not re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_+.-]*", version):
            raise _ConanException("Invalid prebuilt bundle release version: " + version)
        document = _jam_document(identity, _collect(self._conanfile, root))
        meta = root / "meta"
        outputs = {
            root / "prebuilt.jam": document,
            meta / "format": "1\n",
            meta / "id": identity + "\n",
            meta / "version": version + "\n",
        }
        if meta.is_symlink() or (meta.exists() and not meta.is_dir()):
            raise _ConanException("Invalid bundle metadata directory: " + str(meta))
        for path in outputs:
            if path.exists() or path.is_symlink():
                raise _ConanException("Bundle output already exists: " + str(path))
        meta.mkdir(exist_ok=True)
        for path, content in outputs.items():
            path.write_text(content, encoding="utf-8")
