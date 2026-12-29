\page jam-prebuilt-page Prebuilt Dependencies

A Jam project can take third-party libraries from a prebuilt dependency bundle
instead of from the system or from @ref jam-builtin-page "builtin source packages".
A bundle is a self-contained directory of already compiled headers and
libraries for one target platform and configuration, together with a
@c prebuilt.jam manifest and small metadata files under @c meta/. Because
every path in the manifest is relative to the bundle root, a bundle can be
moved or unpacked as a whole.

The @c prebuilt.jam module provides the generic Jam rules to identify, fetch,
import, and enable bundles on top of the common package and component
interface in @ref jam-packages-page "package.jam". It does not define
project-specific command-line flags, download URLs, or provider resolution
policies; those remain in the project's @c Jamconfigure. See @ref jam-usage
for the rest of the configure and build process.

This page covers:

- @ref jam-prebuilt-page-Layout
- @ref jam-prebuilt-page-Manifest
- @ref jam-prebuilt-page-Configure
- @ref jam-prebuilt-page-Fetching
- @ref jam-prebuilt-page-API
- @ref jam-prebuilt-page-Deploy
- @ref jam-prebuilt-page-Produce

@section jam-prebuilt-page-Layout Bundle Directory Layout

One platform and configuration is one directory and one @c .tar.gz archive.
The manifest declares every path explicitly; package names do not determine
physical directories. One common layout keeps complete native package trees in
one directory per package:

@verbatim
prebuilt/<id>/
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
contain @c .. , a drive colon, or a backslash.

The @c meta directory contains single-line plain text files:

- @c meta/format -- manifest format version. @c Prebuilt-Import requires @c 1.
- @c meta/version -- bundle release version string (optional for hand-made
  bundles, checked by @c Prebuilt-Exists when a version is supplied).
- @c meta/id -- bundle platform identity, typically matching @c Prebuilt-Id.
- @c meta/sha256 -- SHA-256 checksum line written by @c Prebuilt-Fetch-Url
  after downloading an archive, and checked by @c Prebuilt-Exists.

@section jam-prebuilt-page-Manifest The prebuilt.jam Manifest

The manifest follows the CPS component model: a package has components, and a
component has a type, artifact locations, usage requirements, and requirements
on other components. The variable names are the properties of
@ref jam-packages-page-Model "package.jam" with a @c prebuilt. prefix:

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
- @c LOCATION is the file loaded at run time (for example a shared library DLL
  or SO, or a static archive). @c LINK_LOCATION is the separate link artifact
  such as a Windows import library. Static libraries have only @c LOCATION. A
  package with several libraries can expose one artifact component per library
  and optionally group them behind an @c interface component.
- @c REQUIRES names components whose includes, definitions, and link arguments
  a consumer needs too. @c DYLD_REQUIRES names components that only the
  dynamic loader needs at run time, so they are deployed with the consumer but
  do not change its compile and link arguments.
- @c DEPENDS lists the direct dependency packages. A package listed here that
  is not part of the bundle must come from another imported bundle or from the
  system.
- @c LINK_FLAGS carry native linker flags such as system libraries (for
  example @c /DEFAULTLIB:crypt32.lib on MSVC).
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

Load @c prebuilt.jam in the project's @c Jamconfigure and call
@c Prebuilt-Import for each required bundle directory:

@code
Load prebuilt.jam ;

Prebuilt-Import $(PREBUILT_ROOT) ;
@endcode

@c Prebuilt-Import verifies @c meta/format, includes @c prebuilt.jam, and
records @c prebuilt.<pkg>.ROOT for every package in the bundle. Repeating an
import with the same root does nothing. Import all required bundles before
enabling packages. The caller is responsible for compatible bundles, unique
package names across them, and the import order.

Before probing a library with its @c *-Configure rule, call
@c Prebuilt-Enable:

@code
Prebuilt-Enable zlib ;
WITH_ZLIB = [ ZLib-Configure zlib ] ;
@endcode

@c Prebuilt-Enable copies the package variables (@c VERSION, @c COMPONENTS,
@c DEPENDS) and component variables into the common @c pkg.* and
@c pkg.component.* variables for @c pkg and all packages in its dependency
graph. Any variable that is already set -- for example via @c -s, @c Jamlocal,
or @c --include=<file> -- is left unchanged so explicit overrides always win.
Relative paths are resolved against the root of the bundle that provides each
package. @c Prebuilt-Enable sets neither @c TARGET nor @c FOUND. The
library's @c *-Configure rule then validates the declared components with the
compiler and persists them through @c Package-Configure.

Prebuilt packages, builtin packages, and system packages all publish the same
variables, so consumer @c Jamfile scripts cannot tell them apart. See
@ref jam-packages-page for the package and component model and @c Package-*
rules, and @ref jam-builtin-page for source-built packages.

@section jam-prebuilt-page-Fetching Platform Identities and Remote Fetching

@c Prebuilt-Id builds a canonical platform tuple @c os-arch-toolset (with an
optional @c -abi suffix) from @c TARGET_OS, @c TARGET_OSPLAT, and @c TOOLSET:

- @c nt and @c win32 map to @c windows; @c macosx maps to @c macos.
- @c x86_64 and @c amd64 map to @c x64; @c aarch64 maps to @c arm64.
- Visual Studio toolsets @c vc* map to @c msvc.

Examples: @c windows-x64-msvc-md, @c windows-x64-msvc-mdd,
@c macos-arm64-clang, @c linux-x64-clang. Whether an ABI suffix is passed (for
example to distinguish dynamic C runtimes on Windows) is decided by the
project's @c Jamconfigure.

@c Prebuilt-Exists checks whether a bundle directory has @c meta/sha256 and,
if a version argument is supplied, whether @c meta/version matches it.
@c Prebuilt-Fetch-Url fetches @c <url>.sha256 first, compares it with
@c <root>/meta/sha256, and downloads and unpacks @c <url> only when the
checksums differ (writing the new checksum to @c meta/sha256). A project can
combine both rules to work offline when a matching bundle is already cached
and fetch only when missing or explicitly updating:

@code
local id = [ Prebuilt-Id $(abi) ] ;
local root = [ FDirName $(TOP) prebuilt $(id) ] ;

if $(PREBUILT_UPDATE) || ! [ Prebuilt-Exists $(root) : $(PREBUILT_VERSION) ]
{
    local url = $(PREBUILT_BASE_URL)/$(id:S=.tar.gz) ;
    Prebuilt-Fetch-Url $(url) : $(root) ;
}

Prebuilt-Import $(root) ;
@endcode

@section jam-prebuilt-page-API Jam Rules

- @c Prebuilt-Id ( abi ? ) \n
  Returns the platform name @c os-arch-toolset with an optional @c -abi suffix.
- @c Prebuilt-Exists ( root : version ? ) \n
  Returns @c root when @c meta/sha256 exists and, if @c version is given,
  @c meta/version equals it.
- @c Prebuilt-Version ( root ) \n
  Returns the content of @c meta/version.
- @c Prebuilt-Fetch-Url ( url : root : headers * ) \n
  Downloads and unpacks the archive when the remote @c .sha256 differs from
  @c meta/sha256. Returns @c root when fetched, empty otherwise.
- @c Prebuilt-Import ( root ) \n
  Registers the bundle at @c root after checking @c meta/format.
- @c Prebuilt-Packages \n
  Returns the names of all imported packages in import order.
- @c Prebuilt-Path ( root : path ) / @c Prebuilt-Paths ( root : paths * ) \n
  Resolve bundle-relative paths to native paths and reject invalid ones.
- @c Prebuilt-Enable ( pkg ) \n
  Fills still-empty package and component variables for @c pkg and its
  dependencies. Returns @c pkg when an imported bundle lists it, otherwise
  empty.

@section jam-prebuilt-page-Deploy Deployment

Runtime files of shared dependencies are copied next to the build output and
installed alongside binaries. A project collects the components of its
available packages, expands both @c REQUIRES and @c DYLD_REQUIRES with
@c Package-RuntimeRequirements-Of, and asks for their runtime files with
@c Package-RuntimeFiles-Of:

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

Because these rules operate on the common package variables, deployment works
identically for prebuilt bundles, packages supplied via @c --include, and
system libraries.

@section jam-prebuilt-page-Produce Creating Prebuilt Dependencies

A bundle is any directory that follows the layout and manifest format above
and can be assembled by hand or by any packaging tool. For Conan-based builds,
a pair of independent Conan extensions -- the @c jam-prebuilt deployer and the
@c JamPrebuilt generator -- can produce either a local @c packages.jam file
for @c --include or a complete relocatable bundle directly from a Conan
dependency graph.

@subsection jam-prebuilt-page-Conan Conan Extensions

Install the extensions into the Conan home once:

@code
conan config install path/to/extensions --target-folder=extensions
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

Without further configuration, @c JamPrebuilt writes @c packages.jam to the
generators folder. It contains the package variables with absolute native
paths of the package folders, as seen after any deployer, and assigns them
with @c ?=. Pass it to configure with @c --include:

@code
conan install . --build=missing -g JamPrebuilt
./jam.sh configure -sCONFIG=debug --debug --include=<generators folder>/packages.jam
@endcode

With @c user.jam_prebuilt:root, the generator writes a relocatable bundle
into that root, normally the deployer folder. Every package folder has to be
inside the root. It writes @c prebuilt.jam, @c meta/format, @c meta/id,
@c meta/version, and a CPS document @c <package>/cps/<name>.cps for each
package. @c user.jam_prebuilt:id and @c user.jam_prebuilt:version are
required in this mode. @c user.jam_prebuilt:names optionally maps Conan
package names to exported package names (for example @c {"mylib":"MyLib"}).

The Conan requirement traits map to component requirements:

- A dependency that exports headers and libraries to its consumer
  (@c transitive_headers and @c transitive_libs) is a @c requires entry in CPS
  and @c REQUIRES in Jam.
- A dependency that exports only headers is @c compile_requires in CPS, and
  one that exports only libraries is @c link_requires. Jam has no separate
  fields and merges both with @c requires into @c REQUIRES.
- A shared dependency without compile or link export that is needed by the
  loader is @c dyld_requires in CPS and @c DYLD_REQUIRES in Jam.
- A Conan component requirement on a local component targets that component of
  the same package. A requirement on @c pkg::comp names a component of another
  package. @c pkg::pkg of a package without components names its single
  component.

The generator finds the import library and, for shared libraries on Windows,
the DLL of every library name in @c cpp_info.libs. A DLL whose name differs
from the library name is found through the name stored in the import library.
Compile and link flags that contain absolute paths cannot be relocated and are
rejected when generating a bundle.

Example command producing a relocatable bundle:

@code
conan install . <profiles and settings> \
    -c:a tools.graph:skip_binaries=False \
    -c user.jam_prebuilt:root=$bundle \
    -c user.jam_prebuilt:id=windows-x64-msvc-md \
    -c user.jam_prebuilt:version=1.0.0 \
    --deployer=jam-prebuilt --deployer-folder=$bundle --output-folder=$bundle \
    -g JamPrebuilt
@endcode
