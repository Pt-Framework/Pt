"""Deploys host packages into a jam prebuilt bundle layout: <folder>/<package>/.

Only the file layout is handled here. The JamPrebuilt generator writes the
bundle metadata and works with any other deployer too. The deployment is
repeatable, a package directory is replaced on every run.

Configuration (optional, set with -c):

  user.jam_deployer:directories        mapping of Conan package names to directories
  user.jam_deployer:excludes           file name patterns that are not copied
  user.jam_deployer:generators_folder  relative folder for the generator output
"""

import os
from pathlib import Path
import re
import shutil

from conan.errors import ConanException

_NAME = re.compile(r"[A-Za-z0-9_][A-Za-z0-9_+.-]*")
_RESERVED = {"CON", "PRN", "AUX", "NUL",
             *("COM" + str(index) for index in range(1, 10)),
             *("LPT" + str(index) for index in range(1, 10))}


def _directory_name(value):
    return (isinstance(value, str) and _NAME.fullmatch(value) is not None
            and not value.endswith(".") and value.split(".")[0].upper() not in _RESERVED)


def _conf(conanfile, name, kind, default):
    return conanfile.conf.get("user.jam_deployer:" + name, default=default, check_type=kind)


def deploy(graph, output_folder, **kwargs):
    conanfile = graph.root.conanfile
    names = _conf(conanfile, "directories", dict, {})
    excludes = _conf(conanfile, "excludes", list, [])
    generators = _conf(conanfile, "generators_folder", str, None)
    if any(not isinstance(pattern, str) or not pattern.strip() for pattern in excludes):
        raise ConanException("Deployment exclusions must be nonempty strings")
    ignore = shutil.ignore_patterns(*excludes)
    output = Path(os.path.abspath(output_folder))

    used = {"meta", "prebuilt.jam"}
    if generators is not None:
        folder = Path(generators)
        if (not generators or folder.anchor or len(folder.parts) != 1
                or not _directory_name(folder.parts[0])):
            raise ConanException("Invalid relative generators folder: " + generators)
        used.add(folder.parts[0].casefold())

    packages = []
    for require, dep in conanfile.dependencies.host.items():
        if require.build or require.test:
            continue
        name = str(dep.ref.name)
        directory = names.get(name, name)
        if not _directory_name(directory) or directory.casefold() in used:
            raise ConanException("Invalid or colliding deployment directory: " + str(directory))
        used.add(directory.casefold())
        if not dep.package_folder or not Path(dep.package_folder).is_dir():
            raise ConanException("Missing host binary for {}; set "
                                 "tools.graph:skip_binaries=False".format(dep.ref))
        source = Path(dep.package_folder).resolve(strict=True)
        if output.resolve().is_relative_to(source) or source.is_relative_to(output.resolve()):
            raise ConanException("Deployment and source package overlap: " + str(source))
        packages.append((name, dep, source, output / directory))

    if not packages:
        raise ConanException("Jam deployer received no host library packages")
    unknown = set(names) - {name for name, dep, source, destination in packages}
    if unknown:
        raise ConanException("Directory mappings name unknown packages: "
                             + ", ".join(sorted(unknown)))

    output.mkdir(parents=True, exist_ok=True)
    for name, dep, source, destination in packages:
        if destination.is_symlink() or destination.is_file():
            destination.unlink()
        elif destination.exists():
            shutil.rmtree(destination)
        shutil.copytree(source, destination, symlinks=True, ignore=ignore)
        dep.set_deploy_folder(str(destination))

    if generators is not None:
        conanfile.folders.generators = generators
