import os
from pathlib import Path
import re
import shutil

from conan.errors import ConanException


def _directory_name(value):
    return (isinstance(value, str)
            and re.fullmatch(r"[A-Za-z0-9_][A-Za-z0-9_+.-]*", value)
            and not value.endswith(".")
            and value.split(".")[0].upper() not in (
                "CON", "PRN", "AUX", "NUL",
                *("COM" + str(index) for index in range(1, 10)),
                *("LPT" + str(index) for index in range(1, 10))))


def deploy(graph, output_folder, **kwargs):
    conanfile = graph.root.conanfile
    names = conanfile.conf.get("user.jam_deployer:directories", default={}, check_type=dict)
    excludes = conanfile.conf.get("user.jam_deployer:excludes", default=[], check_type=list)
    generators = conanfile.conf.get("user.jam_deployer:generators_folder", check_type=str)
    if any(not isinstance(pattern, str) or not pattern.strip() for pattern in excludes):
        raise ConanException("Deployment exclusions must be nonempty strings")
    ignore = shutil.ignore_patterns(*excludes)
    output = Path(os.path.abspath(output_folder))
    if output.is_symlink() or (output.exists() and (
            not output.is_dir() or any(output.iterdir()))):
        raise ConanException("Jam deployer requires an empty output directory: " + str(output))

    packages = []
    directories = {"meta", "prebuilt.jam"}
    if generators is not None:
        folder = Path(generators)
        if (not generators or folder.anchor
                or any(not _directory_name(part) for part in folder.parts)):
            raise ConanException("Invalid relative generators folder: " + generators)
        if folder.parts:
            directory = folder.parts[0].casefold()
            if directory in directories:
                raise ConanException("Colliding generators folder: " + generators)
            directories.add(directory)
        if (not conanfile.folders.base_build
                or Path(conanfile.folders.base_build).resolve() != output.resolve()):
            raise ConanException("A generators subfolder requires --output-folder "
                                 "to equal --deployer-folder")
    for require, dep in conanfile.dependencies.host.items():
        if require.build or require.test:
            continue
        package_type = getattr(dep.package_type, "value", str(dep.package_type))
        if package_type not in ("shared-library", "static-library", "header-library", "library"):
            raise ConanException("Unsupported host package type {}: {}".format(
                package_type, dep.ref))
        name = str(dep.ref.name)
        directory = names.get(name, name)
        if not _directory_name(directory) or directory.casefold() in directories:
            raise ConanException("Invalid or colliding deployment directory: " + str(directory))
        directories.add(directory.casefold())
        if not dep.package_folder or not Path(dep.package_folder).is_dir():
            raise ConanException("Missing host binary for {}; disable skip_binaries".format(
                dep.ref))
        source = Path(dep.package_folder).resolve(strict=True)
        if output.resolve().is_relative_to(source) or source.is_relative_to(output.resolve()):
            raise ConanException("Deployment and source package overlap: " + str(source))
        links = []
        for parent, children, files in os.walk(source, followlinks=False):
            ignored = set(ignore(parent, children + files))
            children[:] = [child for child in children if child not in ignored]
            for entry in children + files:
                if entry in ignored:
                    continue
                path = Path(parent) / entry
                if path.is_symlink():
                    try:
                        target = path.resolve(strict=True).relative_to(source)
                    except (ValueError, OSError, RuntimeError) as error:
                        raise ConanException("Invalid package symlink: " + str(path)) from error
                    if path.is_dir() and path.parent.is_relative_to(source / target):
                        raise ConanException("Recursive package directory symlink: " + str(path))
                    links.append((path.relative_to(source), target, path.is_dir()))
        packages.append((dep, source, output / directory, links))

    if not packages:
        raise ConanException("Jam deployer received no host library packages")
    unknown = set(names) - {str(dep.ref.name) for dep, source, destination, links in packages}
    if unknown:
        raise ConanException("Directory mappings name unknown packages: "
                             + ", ".join(sorted(unknown)))
    output.mkdir(parents=True, exist_ok=True)
    for dep, source, destination, links in packages:
        shutil.copytree(source, destination, symlinks=True, ignore=ignore)
        for relative, target, is_directory in links:
            copied = destination / relative
            if not (destination / target).exists():
                raise ConanException("Deployment excludes a symlink target: " + str(copied))
            copied.unlink()
            copied.symlink_to(os.path.relpath(destination / target, copied.parent),
                              target_is_directory=is_directory)
        dep.set_deploy_folder(str(destination))
    if generators is not None:
        conanfile.folders.generators = str(Path(generators))
