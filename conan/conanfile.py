import os
from subprocess import list2cmdline

from conan import ConanFile
from conan.errors import ConanException, ConanInvalidConfiguration
from conan.tools.build import build_jobs
from conan.tools.env import VirtualBuildEnv
from conan.tools.files import copy
from conan.tools.microsoft import VCVars


class PtConan(ConanFile):
    name = "pt"
    description = "Platinum C++ Framework"
    license = "LGPL-2.1-or-later WITH mif-exception"
    url = "https://github.com/Pt-Framework/Pt"
    package_type = "shared-library"

    settings = "os", "compiler", "build_type", "arch"

    default_options = {
        "*:shared": True,
    }

    # The JamPrebuilt generator comes from conan/extensions. Install it with
    # conan config install conan/extensions --target-folder=extensions.
    # It writes packages.jam, which describes the dependencies for jam.
    generators = "JamPrebuilt"

    # Component, requirements and system libraries. This table drives the
    # build output check, the packaging and the package_info.
    _components = (
        ("Pt", ["zlib::zlib"], []),
        ("Pt-Unit", ["Pt"], []),
        ("Pt-System", ["Pt"], ["Psapi", "bcrypt"]),
        ("Pt-Net", ["Pt", "Pt-System"], ["ws2_32", "Iphlpapi"]),
        ("Pt-Reflex", ["Pt"], []),
        ("Pt-Json", ["Pt", "Pt-System"], []),
        ("Pt-Xml", ["Pt", "Pt-System"], []),
        ("Pt-Lua", ["Pt-Reflex", "Pt-System", "Pt"], []),
        ("Pt-Cosmo", ["Pt-System", "Pt"], []),
        ("Pt-Db", ["Pt", "Pt-System"], []),
        ("Pt-Remoting", ["Pt-System", "Pt"], []),
        ("Pt-Ssl", ["Pt", "Pt-Net", "Pt-System", "openssl::ssl"], []),
        ("Pt-Http", ["Pt", "Pt-System", "Pt-Net", "Pt-Ssl"], []),
        ("Pt-JsonRpc", ["Pt-Json", "Pt-Http", "Pt-Net", "Pt-Remoting", "Pt-System", "Pt"], []),
        ("Pt-XmlRpc", ["Pt-Xml", "Pt-Http", "Pt-Net", "Pt-Remoting", "Pt-System", "Pt"], []),
        ("Pt-Soap", ["Pt-Xml", "Pt-Http", "Pt-Net", "Pt-Remoting", "Pt-System", "Pt"], []),
        ("Pt-Mcp", ["Pt-JsonRpc", "Pt-Json", "Pt-Http", "Pt-Net", "Pt-Remoting",
                    "Pt-System", "Pt"], []),
        ("Pt-Gfx", ["Pt", "Pt-System", "libpng::libpng", "libjpeg::libjpeg",
                    "freetype::freetype"], []),
        ("Pt-Forms", ["Pt", "Pt-System", "Pt-Gfx"], []),
    )

    # Build outputs per library: (package folder, file extension).
    _outputs = (("lib", ".lib"), ("bin", ".dll"), ("bin", ".pdb"))

    def validate(self):
        if self.settings.os != "Windows":
            raise ConanInvalidConfiguration("Pt currently supports Windows builds only")
        if self.settings.compiler != "msvc":
            raise ConanInvalidConfiguration("Pt requires the MSVC compiler")
        if self.settings.arch not in ("x86", "x86_64"):
            raise ConanInvalidConfiguration("Pt currently supports x86 and x86_64 builds only")
        if self.settings.build_type not in ("Debug", "Release"):
            raise ConanInvalidConfiguration("Pt supports the build types Debug and Release only")
        if not self.settings.get_safe("compiler.cppstd"):
            raise ConanInvalidConfiguration("Pt requires compiler.cppstd to be set")
        if self.settings.compiler.runtime != "dynamic":
            raise ConanInvalidConfiguration("Pt requires the dynamic MSVC runtime (/MD or /MDd)")
        if self.settings.compiler.runtime_type != str(self.settings.build_type):
            raise ConanInvalidConfiguration("MSVC runtime_type must match the build_type")

    def layout(self):
        self.folders.root = ".."
        self.folders.source = "."

    def export_sources(self):
        src = os.path.normpath(os.path.join(self.recipe_folder, ".."))
        # Patterns without a leading wildcard only match at the repository root.
        copy(self, "*", src=src, dst=self.export_sources_folder,
             excludes=[".git", ".github", ".vs", ".vscode", ".local", ".grok",
                       ".conan2*", "build", "tmp", "deps", "prebuilt",
                       "deploy", "deploy-*", "export", "export-*",
                       "conan", "conan-*", "doc",
                       "Jamrules*", "Jamlocal", "vc140.*", "*.conan.lock"])

    def requirements(self):
        self.requires("libpng/[>=1.6 <2]")
        self.requires("zlib/[>=1.2.11 <2]")
        self.requires("libjpeg/[>=9e]")
        self.requires("freetype/[>=2.10 <3]")
        self.requires("openssl/[>=3.0 <4]")

    def generate(self):
        VirtualBuildEnv(self).generate()
        VCVars(self).generate()

    def _jam(self, arguments):
        self.run("jam.bat {}".format(list2cmdline(arguments)), cwd=self.source_folder)

    def build(self):
        config = str(self.settings.build_type).lower()
        packages = os.path.join(self.generators_folder, "packages.jam")

        configure = [
            "configure",
            "-sCONFIG={}".format(config),
            "-sTARGET_OSPLAT={}".format(self.settings.arch),
            "--stdc++={}".format(self.settings.compiler.cppstd),
            "--include={}".format(packages),
            "--with-openssl",
            "--with-direct2d",
        ]
        if self.settings.build_type == "Debug":
            configure.append("--debug")
        else:
            configure += ["--optimize", "--debug-info"]

        self._jam(configure)
        self._jam(["switch", config])
        self._jam(["-q", "-j{}".format(build_jobs(self))])

    def package(self):
        config = str(self.settings.build_type).lower()
        build_dir = os.path.join(self.source_folder, "build", config)
        names = [name for name, requires, system_libs in self._components]

        missing = [name + extension
                   for name in names
                   for folder, extension in self._outputs
                   if not os.path.isfile(os.path.join(build_dir, name + extension))]
        if missing:
            raise ConanException("Missing build outputs in {}: {}".format(
                build_dir, ", ".join(missing)))

        copy(self, "LICENSE",
             src=self.source_folder,
             dst=os.path.join(self.package_folder, "licenses"))

        copy(self, "*",
             src=os.path.join(self.source_folder, "include"),
             dst=os.path.join(self.package_folder, "include"),
             excludes=["Pt/Cma/*"])

        for name in names:
            for folder, extension in self._outputs:
                copy(self, name + extension, src=build_dir,
                     dst=os.path.join(self.package_folder, folder), keep_path=False)

    def package_info(self):
        for name, requires, system_libs in self._components:
            component = self.cpp_info.components[name]
            component.libs = [name]
            component.includedirs = ["include"]
            if requires:
                component.requires = requires
            if system_libs:
                component.system_libs = system_libs
