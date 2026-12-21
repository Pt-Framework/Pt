import os
from subprocess import list2cmdline

from conan import ConanFile
from conan.errors import ConanException, ConanInvalidConfiguration
from conan.tools.files import copy
from conan.tools.env import VirtualBuildEnv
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

    _libraries = (
        "Pt-Forms", "Pt-Gfx", "Pt-Soap", "Pt-XmlRpc", "Pt-JsonRpc", "Pt-Mcp",
        "Pt-Http", "Pt-Ssl", "Pt-Remoting", "Pt-Cosmo", "Pt-Db", "Pt-Lua",
        "Pt-Reflex", "Pt-Xml", "Pt-Json", "Pt-Net", "Pt-System", "Pt-Unit", "Pt",
    )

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
        runtime_type = "Debug" if self.settings.build_type == "Debug" else "Release"
        if self.settings.compiler.runtime_type != runtime_type:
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
                       "Jamrules*", "vc140.*", "*.conan.lock"])

    def requirements(self):
        self.requires("libpng/[>=1.6 <2]")
        self.requires("zlib/[>=1.2.11 <2]")
        self.requires("libjpeg/[>=9e]")
        self.requires("freetype/[>=2.10 <3]")
        self.requires("openssl/[>=3.0 <4]")

    def generate(self):
        VirtualBuildEnv(self).generate()
        VCVars(self).generate()

    def _dependency_args(self):
        dependencies = {
            dependency.ref.name: dependency
            for dependency in self.dependencies.host.values()
        }
        arguments = []

        for package, dependency in dependencies.items():
            info = dependency.cpp_info.aggregated_components()
            includes = [path.replace("\\", "/") for path in info.includedirs]
            libdirs = [path.replace("\\", "/") for path in info.libdirs]
            defines = ["/D{}".format(define) for define in info.defines]
            linkflags = list(info.sharedlinkflags)

            defines += ["/I{}".format(path) for path in includes if " " in path]
            linkflags += ["/LIBPATH:{}".format(path) for path in libdirs if " " in path]
            defines += info.cxxflags
            libraries = [
                library if library.lower().endswith(".lib") else library + ".lib"
                for library in info.libs + info.system_libs
            ]
            libraries += [path.replace("\\", "/") for path in info.objects]

            depends = []
            linkdepends = []
            for requirement, child in dependency.dependencies.direct_host.items():
                child_name = child.ref.name
                if child_name not in dependencies:
                    continue
                depends.append(child_name)
                if (str(dependency.package_type) != "shared-library"
                        or requirement.transitive_headers or requirement.transitive_libs):
                    linkdepends.append(child_name)

            fields = {
                "INCLUDES": " ".join(path for path in includes if " " not in path),
                "LIBDIR": " ".join(path for path in libdirs if " " not in path),
                "DEFINES": list2cmdline(defines),
                "LINKLIBS": list2cmdline(libraries),
                "LINKFLAGS": list2cmdline(linkflags),
                "DEPENDS": " ".join(depends),
                "LINKDEPENDS": " ".join(linkdepends),
            }
            for field, value in fields.items():
                if value:
                    if field in ("DEFINES", "LINKLIBS", "LINKFLAGS"):
                        value = '"{}"'.format(value)
                    arguments.append("-s{}.{}={}".format(package, field, value))

        return arguments

    def build(self):
        is_debug = str(self.settings.build_type) == "Debug"
        config = str(self.settings.build_type).lower()

        configure_args = [
            "configure",
            "-sCONFIG={}".format(config),
            "-sTARGET_OSPLAT={}".format(self.settings.arch),
            "--with-openssl",
            "--with-direct2d",
            "--stdc++={}".format(self.settings.compiler.cppstd),
        ]
        configure_args += self._dependency_args()

        if is_debug:
            configure_args.append("--debug")
        else:
            configure_args += ["--optimize", "--debug-info"]

        self.run("jam.bat {}".format(list2cmdline(configure_args)),
                 cwd=self.source_folder)
        self.run("jam.bat switch {}".format(config),
                 cwd=self.source_folder)
        self.run("jam.bat -q -j8",
                 cwd=self.source_folder)

    def package(self):
        config = str(self.settings.build_type).lower()
        build_dir = os.path.join(self.source_folder, "build", config)

        missing = [library + extension
                   for library in self._libraries
                   for extension in (".lib", ".dll", ".pdb")
                   if not os.path.isfile(os.path.join(build_dir, library + extension))]
        if missing:
            raise ConanException("Missing build outputs in {}: {}".format(build_dir, ", ".join(missing)))

        copy(self, "LICENSE",
             src=self.source_folder,
             dst=os.path.join(self.package_folder, "licenses"))

        copy(self, "*",
             src=os.path.join(self.source_folder, "include"),
             dst=os.path.join(self.package_folder, "include"),
             excludes=["Pt/Cma/*"])

        for library in self._libraries:
            copy(self, library + ".lib", src=build_dir,
                 dst=os.path.join(self.package_folder, "lib"), keep_path=False)
            copy(self, library + ".dll", src=build_dir,
                 dst=os.path.join(self.package_folder, "bin"), keep_path=False)
            copy(self, library + ".pdb", src=build_dir,
                 dst=os.path.join(self.package_folder, "bin"), keep_path=False)

    def package_info(self):
        components = (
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
            ("Pt-Mcp", ["Pt-JsonRpc", "Pt-Json", "Pt-Http", "Pt-Net", "Pt-Remoting", "Pt-System", "Pt"], []),
            ("Pt-Gfx", ["Pt", "Pt-System", "libpng::libpng", "libjpeg::libjpeg",
                        "freetype::freetype"], []),
            ("Pt-Forms", ["Pt", "Pt-System", "Pt-Gfx"], []),
        )

        for name, requires, system_libs in components:
            component = self.cpp_info.components[name]
            component.libs = [name]
            component.includedirs = ["include"]
            if requires:
                component.requires = requires
            if system_libs:
                component.system_libs = system_libs
