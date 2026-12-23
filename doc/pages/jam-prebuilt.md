\page jam-prebuilt-page Prebuilt Dependencies

A Jam project can take third-party libraries from a prebuilt dependency bundle
instead of from the system or from sources in the tree. A bundle is a directory
of already compiled headers and libraries for one platform. The published
bundles might include zlib, libpng, libjpeg, FreeType or OpenSSL.

The bundle is placed under the @c prebuilt directory in the project root. Each
platform has its own subdirectory, for example @c prebuilt/windows-x64-msvc-md.
Those files contain no absolute paths, so the directory can be moved or unpacked
as a whole.

Prebuilt libraries are used only when passing @c --with-prebuilt. They do not
replace the compiler, and they do not change the global compiler or linker
flags. See @ref jam-usage for the rest of the configure and build process.

@section jam-prebuilt-page-Using Using Prebuilt Dependencies

The usual command uses the matching bundle under @c prebuilt when it is
present and belongs to the current release, downloads it otherwise, then
configures the build:

@code
jam.bat configure --with-prebuilt
./jam.sh configure --with-prebuilt
@endcode

Jam picks the platform folder from the current OS, CPU and toolset. An explicit
name pins the folder under @c prebuilt:

@code
./jam.sh configure --with-prebuilt=windows-x64-msvc-md
./jam.sh configure --with-prebuilt=macos-arm64-clang
@endcode

A download happens only when the folder has no @c meta/sha256 or when its
@c meta/version differs from @c PREBUILT_RELEASE (the version without the
@c prebuilt-deps- prefix). Otherwise configure does not contact the network, so
it also works offline with a present folder. A folder without @c meta/version,
such as a hand-made bundle, does not match and is downloaded; write
@c meta/version with the release to keep it.

To keep working offline with a bundle that is older than @c PREBUILT_RELEASE,
pass the installed version, which is the content of @c meta/version:

@code
./jam.sh configure --with-prebuilt -sPREBUILT_RELEASE=<installed version>
@endcode

To check the server for a changed archive although the folder is current, add
@c --prebuilt-update. Jam compares the remote @c .sha256 line with
@c meta/sha256 and downloads only when they differ. That flag does nothing on
its own; it only modifies @c --with-prebuilt. A dropped connection fails
configure.

@code
./jam.sh configure --with-prebuilt --prebuilt-update
./jam.sh configure --with-prebuilt=windows-x64-msvc-md --prebuilt-update
@endcode

The platform folder name is @c os-arch-toolset, with an extra suffix on
Windows. Jam builds it from @c TARGET_OS, @c TARGET_OSPLAT and @c TOOLSET:

- @c nt / @c win32 become @c windows; @c macosx becomes @c macos
- @c x86_64 / @c amd64 become @c x64; @c aarch64 becomes @c arm64, and @c arm
  becomes @c arm64 on macOS
- Visual Studio toolsets @c vc* become @c msvc; the default toolset @c gcc
  becomes @c clang on macOS

Examples:

- @c windows-x64-msvc-md
- @c windows-x64-msvc-mdd
- @c macos-arm64-clang
- @c linux-x64-clang

Windows always has a suffix for the C runtime. A debug build without
optimization maps to @c mdd, otherwise @c md. Other operating systems omit the
suffix until a second runtime variant exists. The project's debug/release
setting and that Windows suffix are separate: on Linux and macOS the same
folder is used for both debug and release builds.

The default location is @c prebuilt/<name> in the project root. The download
uses the release tag @c PREBUILT_NAME, which is @c prebuilt-deps- followed by
@c PREBUILT_RELEASE (default @c 2026.12.0, so the tag is
@c prebuilt-deps-2026.12.0).
Published dependency tags have the form @c prebuilt-deps-YYYY.MM.N: the month is always two
digits, and @c N starts at @c 0 for the first bundle of that month. The
archive URL ends with the tag and the platform name:

@verbatim
https://github.com/Pt-Framework/Pt/releases/download/<PREBUILT_NAME>/<name>.tar.gz
@endverbatim

The checksum is the same URL with @c .sha256 appended, for example
@c windows-x64-msvc-md.tar.gz.sha256. That file is one line, the SHA-256
of the archive. After a download Jam stores the same line at
@c prebuilt/<name>/meta/sha256. A configure with @c --prebuilt-update
compares the two lines.
The archive also contains @c meta/format, @c meta/version and @c meta/id,
each one line. @c format is @c 1. @c version is the release tag without
the @c prebuilt-deps- prefix. @c id is the platform folder name.

Settings made explicitly always win. The component variables of a package
(for example @c zlib.INCLUDES, @c zlib.LOCATION or @c zlib.REQUIRES, see
@ref jam-prebuilt-page-Manifest) set on the command line, in the environment,
in @c Jamlocal or in a file passed with @c --include are not replaced by the
bundle. A flag that builds a package from sources in the tree also skips the
bundle for that package. The following commands keep a hand-chosen zlib or
build zlib from sources, while still using the bundle for the other libraries:

@code
./jam.sh configure --with-prebuilt -szlib.INCLUDES=/opt/zlib/include
./jam.sh configure --with-prebuilt --with-inline-zlib
@endcode

@c --include=<file> hands package descriptions to configure, see
@ref jam-usage. The file uses the same variables as a manifest, but with
absolute paths and @c ?= assignments. A package manager integration can use it
for dependencies that live outside a bundle, see @ref jam-prebuilt-page-Conan.

Flags such as @c --with-inline-zlib, @c --with-inline-libpng,
@c --with-inline-libjpeg and @c --with-inline-freetype skip the corresponding
Configure probe and build that package from sources in the tree.

For zlib, png, jpeg and FreeType, configure looks for each library in this
order:

@verbatim
--with-inline-xxx  ->  Builtin-Configure
        |
        |  else
        v
Prebuilt-Enable (only with --with-prebuilt)  ->  *-Configure pkg
        |
        |  else
        v
Builtin-Configure fallback
@endverbatim

@c Prebuilt-Enable fills only still-empty package and component variables.
@c *-Configure pkg then reads those values: prebuilt paths, @c -s hints, or an
empty system probe (pkg-config and compiler paths). There is no fallback from
one platform folder to another. If the chosen folder is missing, configure
downloads it; it reports an error only when that download fails. If the
probe fails, zlib, png, jpeg and FreeType fall
back to sources in the tree.

OpenSSL and mbedTLS are the Pt-Ssl backends. Builtin runs only for
@c --with-inline-openssl or @c --with-inline-mbedtls. @c --with-openssl and
@c --with-mbedtls name the prebuilt or system backend. With no SSL flag,
configure probes openssl, then mbedtls, then @c nossl.

@section jam-prebuilt-page-Layout Bundle Directory Layout

One platform and configuration is one directory and one tar.gz archive. The
manifest declares every path explicitly, package names do not determine
physical directories. The Conan @c jam-prebuilt deployer keeps complete native
package trees in one directory per package, for example:

@verbatim
prebuilt/<name>/
  meta/format
  meta/version
  meta/id
  meta/sha256
  prebuilt.jam
  zlib/
    include/zlib.h
    lib/zdll.lib
    bin/zlib1.dll
    cps/zlib.cps
  freetype/
    include/ft2build.h
    include/freetype2/...
    lib/freetype.lib
    bin/freetype-6.dll
    cps/freetype.cps
  openssl/
    include/openssl/...
    lib/libssl.lib libcrypto.lib
    bin/libssl-3-x64.dll libcrypto-3-x64.dll
    cps/openssl.cps
@endverbatim

This is one possible layout, not a format requirement. Every path in the
manifest is relative to the bundle root and uses @c / regardless of the host
OS. The importer converts them to native paths. A path must not be absolute,
contain @c .. , a drive colon or a backslash. A bundle can be moved as a whole.

The project calls @c Prebuilt-Import root for each required bundle. That rule
reads @c meta/format, includes @c prebuilt.jam and assigns
@c prebuilt.<pkg>.ROOT to its packages. This root is importer state, not a
manifest field. Repeating an import with the same root does nothing. Import
all required bundles before enabling packages. The caller is responsible for
compatible bundles, unique package names across them and the import order.

@section jam-prebuilt-page-Manifest The prebuilt.jam Manifest

The manifest follows the CPS model: a package has components, a component has
a type, locations, usage requirements and requirements on other components.
The names are the variables of @c package.jam without the @c prebuilt.
prefix.

@verbatim
prebuilt.ID = <bundle identity> ;
prebuilt.PACKAGES = <package names> ;

prebuilt.<pkg>.VERSION    = <package version> ;
prebuilt.<pkg>.COMPONENTS = <component names> ;
prebuilt.<pkg>.DEPENDS    = <direct dependency packages> ;

prebuilt.<component>.TYPE          = archive | dylib | interface ;
prebuilt.<component>.INCLUDES      = <directories> ;
prebuilt.<component>.DEFINITIONS   = <definitions> ;
prebuilt.<component>.COMPILE_FLAGS = <compiler flags> ;
prebuilt.<component>.LOCATION      = <library file> ;
prebuilt.<component>.LINK_LOCATION = <import library> ;
prebuilt.<component>.REQUIRES      = <components> ;
prebuilt.<component>.DYLD_REQUIRES = <components> ;
prebuilt.<component>.LINK_FLAGS    = <linker flags> ;
@endverbatim

- A component name is @c pkg.name. A component named like its package is just
  @c pkg, so a single-library package uses @c prebuilt.zlib.TYPE and
  @c prebuilt.zlib.LOCATION. @c COMPONENTS lists the names without the
  package prefix.
- @c LOCATION is the file that is loaded at run time, the DLL of a Windows
  shared library. @c LINK_LOCATION is the import library, which a Windows
  consumer links against. Static libraries have only @c LOCATION. A package with
  several libraries is an @c interface component that requires one artifact
  component per library.
- @c REQUIRES names components whose includes, definitions and link arguments
  a consumer needs too. @c DYLD_REQUIRES names components that only the
  loader needs at run time, so they are deployed with the consumer but do not
  change its compile and link arguments. A dependency on a package with several
  components lists the components.
- @c DEPENDS lists the direct dependency packages. A package listed here
  that is not part of the bundle must come from another bundle or from the
  system.
- @c LINK_FLAGS carry system libraries, for example
  @c /DEFAULTLIB:crypt32.lib on MSVC.
- Empty properties are omitted.

@verbatim
prebuilt.ID = windows-x64-msvc-md ;
prebuilt.PACKAGES = libpng openssl zlib ;

prebuilt.zlib.VERSION = 1.3.1 ;
prebuilt.zlib.COMPONENTS = zlib ;
prebuilt.zlib.TYPE = dylib ;
prebuilt.zlib.INCLUDES = zlib/include ;
prebuilt.zlib.LOCATION = zlib/bin/zlib1.dll ;
prebuilt.zlib.LINK_LOCATION = zlib/lib/zdll.lib ;

prebuilt.libpng.VERSION = 1.6.59 ;
prebuilt.libpng.COMPONENTS = libpng ;
prebuilt.libpng.DEPENDS = zlib ;
prebuilt.libpng.TYPE = dylib ;
prebuilt.libpng.INCLUDES = libpng/include ;
prebuilt.libpng.LOCATION = libpng/bin/libpng16.dll ;
prebuilt.libpng.LINK_LOCATION = libpng/lib/libpng16.lib ;
prebuilt.libpng.DYLD_REQUIRES = zlib ;

prebuilt.openssl.VERSION = 3.6.5 ;
prebuilt.openssl.COMPONENTS = ssl crypto ;
prebuilt.openssl.DEPENDS = zlib ;
prebuilt.openssl.ssl.TYPE = dylib ;
prebuilt.openssl.ssl.INCLUDES = openssl/include ;
prebuilt.openssl.ssl.LOCATION = openssl/bin/libssl-3-x64.dll ;
prebuilt.openssl.ssl.LINK_LOCATION = openssl/lib/libssl.lib ;
prebuilt.openssl.ssl.REQUIRES = openssl.crypto ;
prebuilt.openssl.crypto.TYPE = dylib ;
prebuilt.openssl.crypto.INCLUDES = openssl/include ;
prebuilt.openssl.crypto.LOCATION = openssl/bin/libcrypto-3-x64.dll ;
prebuilt.openssl.crypto.LINK_LOCATION = openssl/lib/libcrypto.lib ;
prebuilt.openssl.crypto.LINK_FLAGS = /DEFAULTLIB:crypt32.lib /DEFAULTLIB:ws2_32.lib ;
prebuilt.openssl.crypto.DYLD_REQUIRES = zlib ;
@endverbatim

@section jam-prebuilt-page-Configure Configure Integration

@c Prebuilt-Enable pkg copies the package variables @c VERSION, @c COMPONENTS
and @c DEPENDS and the component variables into the common
@c pkg.* and @c pkg.component.* variables, for the package and for the
packages it depends on. A variable that is already set, for example by
@c -s, @c Jamlocal or @c --include, is kept. Paths are resolved against the
root of the bundle that provides the package. @c Prebuilt-Enable sets neither
@c TARGET nor @c FOUND. The package's configure rule (for example
@c ZLib-Configure) tests the declared components with the compiler and sets
@c pkg.FOUND through @c Package-Configure, which also persists the values in
the configuration.

Prebuilt packages and packages built from sources in the tree use the same
variables, so a consumer cannot tell them apart. See @c package.jam for the
@c Package-* rules.

@section jam-prebuilt-page-API Jam Rules

- @c Prebuilt-Id ( abi ? ) \n
  Returns the platform name @c os-arch-toolset with an optional @c -abi suffix.
- @c Prebuilt-Exists ( root : version ? ) \n
  Returns @c root when @c meta/sha256 exists and, if @c version is given,
  @c meta/version equals it.
- @c Prebuilt-Version ( root ) \n
  Returns the content of @c meta/version.
- @c Prebuilt-Fetch-Url ( url : root : headers * ) \n
  Downloads and unpacks the archive when the remote checksum differs from
  @c meta/sha256. Returns @c root when fetched, empty otherwise.
- @c Prebuilt-Import ( root ) \n
  Registers the bundle at @c root after checking @c meta/format.
- @c Prebuilt-Packages \n
  Returns the names of all imported packages.
- @c Prebuilt-Path ( root : path ) / @c Prebuilt-Paths ( root : paths * ) \n
  Resolve bundle-relative paths to native paths and reject invalid ones.
- @c Prebuilt-Enable ( pkg ) \n
  Fills the package variables for @c pkg and its dependencies. Returns @c pkg
  when an imported bundle lists it, otherwise empty.

@section jam-prebuilt-page-Deploy Deployment

The runtime files of the packages that are used are copied next to the build
output and installed. A consumer collects the components, follows
@c REQUIRES and @c DYLD_REQUIRES and asks for their runtime files:

@code
local runtime ;
for local pkg in zlib libpng libjpeg freetype openssl
{
    if [ Package-Avail $(pkg) ]
    {
        runtime += [ Package-Components $(pkg) ] ;
    }
}

runtime = [ Package-RuntimeRequirements-Of $(runtime) ] ;
for local file in [ Package-RuntimeFiles-Of $(runtime) ]
{
    # copy or install file
}
@endcode

The Jamfile of Pt does this for the dependencies of the build. Because the
rules use the common package variables, it works the same for a bundle, for a
package described by @c --include and for a system library.

@section jam-prebuilt-page-Produce Creating Prebuilt Dependencies

A bundle is any directory that follows the layout above. It can be written by
hand. The Conan extensions in @c conan/extensions create bundles from a Conan
dependency graph without a separate packaging step.

@subsection jam-prebuilt-page-Conan Conan Extensions

Install the extensions into the Conan home once:

@code
conan config install conan/extensions --target-folder=extensions
@endcode

The deployer and the generator are independent. Each works with other Conan
deployers and generators, and neither needs the other.

- The @c jam-prebuilt deployer (@c --deployer=jam-prebuilt) copies the
  package folder of every host package into @c <deployer folder>/<package>. It
  handles only the file layout. A repeated run replaces the package
  directories. The optional @c user.jam_deployer:directories maps package names
  to directory names, @c user.jam_deployer:excludes lists file name patterns
  that are not copied, and @c user.jam_deployer:generators_folder selects a
  relative folder for the output of other generators, for example @c cmake.
- The @c JamPrebuilt generator (@c -g JamPrebuilt) builds one package model
  from @c cpp_info and the requirement traits and renders it.

Without further configuration, @c JamPrebuilt writes
@c packages.jam to the generators folder. It contains the package variables
with absolute native paths of the package folders, as seen after any deployer,
and assigns them with @c ?=. Pass it to configure:

@code
conan install conan --build=missing -g JamPrebuilt
jam.bat configure -sCONFIG=debug --debug --include=<generators folder>/packages.jam
@endcode

This is how the @c pt recipe passes its dependencies to Jam.

With @c user.jam_prebuilt:root, the generator writes a relocatable bundle
into that root, normally the deployer folder. Every package folder has to
be inside the root. It writes @c prebuilt.jam, @c meta/format, @c meta/id,
@c meta/version and a CPS document @c <package>/cps/<name>.cps for each package.
@c user.jam_prebuilt:id and @c user.jam_prebuilt:version are required then.
@c user.jam_prebuilt:names maps Conan package names to the exported package
names, for example @c {"pt":"Pt"}.

The Conan requirement traits map to the component requirements:

- A dependency that exports headers and libraries to its consumer
  (@c transitive_headers and @c transitive_libs) is a @c requires entry in CPS and
  in @c REQUIRES in Jam.
- A dependency that exports only headers is @c compile_requires in CPS, one that
  exports only libraries is @c link_requires. Jam has no separate fields and
  merges both with @c requires into @c REQUIRES.
- A shared dependency without compile or link export that is needed by the
  loader is @c dyld_requires in CPS and @c DYLD_REQUIRES in Jam.
- A Conan component requirement on a local component is a requirement on that
  component of the same package. A requirement on @c pkg::comp names a component
  of another package. @c pkg::pkg of a package without components names its
  single component.

The generator finds the import library and, for shared libraries on Windows,
the DLL of every library name in @c cpp_info.libs. A DLL whose name differs
from the library name is found through the name stored in the import library.
Compile and link flags that contain absolute paths cannot be relocated and
are rejected for a bundle.

Example for the dependencies bundle:

@code
conan install conan/deps <profiles and settings> `
    -c:a tools.graph:skip_binaries=False `
    -c user.jam_prebuilt:root=$bundle -c user.jam_prebuilt:id=windows-x64-msvc-md `
    -c user.jam_prebuilt:version=2026.12.0 `
    --deployer=jam-prebuilt --deployer-folder=$bundle --output-folder=$bundle `
    -g JamPrebuilt
@endcode

@subsection jam-prebuilt-page-ConanReleases Release Workflows

The workflows @c release-pt-deps.yml and @c release-pt.yml share the
composite action @c .github/actions/setup-conan, which installs Conan, the
build tools and the extensions. Both build the Windows variants @c md and
@c mdd.

- The dependencies workflow installs @c conan/deps with the @c jam-prebuilt
  deployer and the @c JamPrebuilt generator and publishes the archive, its
  checksum and the Conan lockfile. A committed
  @c conan/deps/<id>.conan.lock freezes the versions.
- The Pt workflow builds the @c pt recipe with @c conan create, then installs
  @c pt with the deployer, @c JamPrebuilt, @c CMakeDeps and @c MSBuildDeps. The
  bundle contains Pt and its dependencies, with the CMake files in
  @c cmake and @c Pt.props at the root. The package @c pt is exported as
  @c Pt.

Both workflows unpack the archive like a download and run
@c .github/scripts/validate-prebuilt.ps1. The script checks the metadata and the CPS
documents and lets @c jam configure take the dependencies from the bundle.
A package that is not found in the bundle fails the test instead of being built
from sources.
