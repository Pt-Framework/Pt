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
- @c x86_64 / @c amd64 become @c x64; @c aarch64 becomes @c arm64
- Visual Studio toolsets @c vc* become @c msvc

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

Settings made explicitly always win. If any of the dotted package flags
(@c pkg.INCLUDES, @c pkg.DEFINES, @c pkg.LINKLIBS, @c pkg.LIBDIR,
@c pkg.LINKFLAGS) are set on the command line or in the environment, or if
a flag is passed that builds that package from sources in the tree, prebuilt
paths are not applied to that package. The following commands keep a
hand-chosen zlib or build zlib from sources, while still using the bundle
for the other libraries:

@code
./jam.sh configure --with-prebuilt -szlib.INCLUDES=/opt/zlib/include
./jam.sh configure --with-prebuilt --with-inline-zlib
@endcode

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

@c Prebuilt-Enable fills only still-empty flag variables. @c *-Configure pkg
then reads those values: prebuilt paths, @c -s hints, or an empty system
probe (pkg-config and compiler paths). There is no fallback from one
platform folder to another. If the chosen folder is missing, configure
downloads it; it reports an error only when that download fails. If the
probe fails, zlib, png, jpeg and FreeType fall
back to sources in the tree.

OpenSSL and mbedTLS are the Pt-Ssl backends. Builtin runs only for
@c --with-inline-openssl or @c --with-inline-mbedtls. @c --with-openssl and
@c --with-mbedtls name the prebuilt or system backend. With no SSL flag,
configure probes openssl, then mbedtls, then @c nossl.

@section jam-prebuilt-page-Layout Bundle Directory Layout

One platform and configuration is one directory and one tar.gz archive.
The manifest declares every package path explicitly. Package names do not
determine physical directories. The optional Conan @c jam-prebuilt deployer keeps complete
native package trees in one directory per package, for example:

@verbatim
prebuilt/<name>/
  meta/format
  meta/version
  meta/id
  meta/sha256
  prebuilt.jam
  zlib/
    include/zlib.h
    lib/zlib.lib          (or libz.a / libz.dylib)
    bin/zlib.dll          (omitted for static)
  libpng/
    include/png.h
    lib/png16.lib
    bin/libpng16.dll
  libjpeg/
    include/...
    lib/...
    bin/...
  freetype/
    include/ft2build.h
    include/freetype2/...
    lib/freetype.lib
    bin/freetype.dll
  openssl/
    include/openssl/...
    lib/libssl.lib libcrypto.lib
    bin/...
@endverbatim

This is one possible layout, not a format requirement. @c INCLUDES, @c LIBDIR
and @c BINDIR contain all include, library and binary directories relative to
the package's bundle root. No directory is added implicitly. An empty list
means no directory for that role. Several directories per role are supported.

For example, @c zlib may use @c host/zlib/1.3.1/Release/x86_64/include, or
@c third-party/z/headers. @c Pt may be the directory of the logical Conan
package @c pt. All paths use @c / in the manifest, regardless of host OS;
the importer converts them to native paths.

The directory can be moved as a whole because it contains no absolute paths.
The project calls @c Prebuilt-Import root for each required bundle; that rule
includes @c prebuilt.jam from the bundle directory and assigns
@c prebuilt.<pkg>.ROOT to its packages. This root is importer state, not a
manifest field. Repeating an import with an identical root argument does nothing.
Import all required bundles before enabling packages. The caller is responsible
for compatible bundles, unique package names across them and the correct import
order. The importer adds no collision, dependency-completeness or ABI checks.

@section jam-prebuilt-page-Manifest The prebuilt.jam Manifest

Each bundle contains one Jam data file at @c prebuilt.jam in the bundle
root. It assigns variables only: no rules, no include guard, and no toolset
flags. The rules that use those variables live in @c jam/lib/prebuilt.jam.
Unknown fields are ignored by Jam.

The bundle's @c meta/format is the only format version. It remains @c 1 and
covers the bundle layout and its Jam manifest.

Bundle-wide variables, local to each import:

- @c prebuilt.ID is the platform/bundle identity, also used for archive names.
- @c prebuilt.PACKAGES lists the package names that have dotted keys.

Per-package variables use the form @c prebuilt.<pkg>.<FIELD>. Omit empty
lists except @c LINKDEPENDS, which is emitted for every package, including
an explicitly empty assignment. Values are names, tokens, or paths relative to
the package's bundle root, never raw flags
(@c -l, @c -I, @c -D, @c -framework, @c /LIBPATH):

- @c prebuilt.<pkg>.LIBS: library names inside the bundle
  (@c zlib, @c png16, @c ssl @c crypto). Not @c -lssl or @c zlib.lib.
- @c prebuilt.<pkg>.DEPENDS: direct dependencies, including packages supplied
  by another imported bundle.
- @c prebuilt.<pkg>.LINKDEPENDS: direct dependencies exported to link consumers.
  Each must also be in @c DEPENDS. Empty means no additional package link requirements.
- @c prebuilt.<pkg>.SYSLIBS: OS linker names that are not in the archive
  (@c crypt32, @c ws2_32). Jam applies @c FLinkLibs.
- @c prebuilt.<pkg>.FRAMEWORKS: macOS framework names.
- @c prebuilt.<pkg>.DEFINES: preprocessor tokens, not @c -D.
- @c prebuilt.<pkg>.INCLUDES: all include paths relative to the package's bundle root.
- @c prebuilt.<pkg>.LIBDIR: all library search/source paths relative to the package's bundle root.
- @c prebuilt.<pkg>.BINDIR: all binary source paths relative to the package's bundle root.
- @c prebuilt.<pkg>.LINKFLAGS: extra linker flags.
- @c prebuilt.<pkg>.RUNTIME_BIN: required runtime files assigned to the binary
  role, as bundle-relative paths, for example @c zlib/runtime/zlib1.dll.
- @c prebuilt.<pkg>.RUNTIME_LIB: required runtime files assigned to the library
  role, for example @c zlib/libraries/libz.so.1. Roles do not depend on directory
  names or depth. Static packages need neither runtime list. Programs, plugins
  and optional modules do not belong in these lists.
- @c prebuilt.<pkg>.VERSION: version string for documentation.

Optional fields (ignored by Jam, available for other tools):

- @c prebuilt.<pkg>.LICENSE: SPDX identifier
- @c prebuilt.<pkg>.URL: upstream URL
- @c prebuilt.<pkg>.SHA256: checksum of key artifacts
- any other @c prebuilt.<pkg>.* key

Each package entry describes its own libraries, flags and paths. Direct
dependencies are package names in @c DEPENDS; their usage is not copied into
this entry. @c LINKDEPENDS describes the exported consumer link interface.
Static providers export dependencies required to resolve their objects;
shared providers export only requirements their consumers must additionally
link, usually none. This contract applies to shared and static libraries alike.
Multiple libraries of one package, such as OpenSSL's ssl and crypto, remain
in that package's @c LIBS list.

@c Prebuilt-Enable imports the own metadata of a package and its imported
dependencies. It maps @c DEPENDS onto the common package interface without
flattening the graph, and publishes @c LINKDEPENDS as @c pkg.LINKDEPENDS.
Already selected providers and explicit usage hints are preserved. Dependencies
can come from another imported bundle; each package's component paths use its
own root. There are no version ranges or automatic searches for additional
bundles.

The file does not set @c pkg.INCLUDES. @c Prebuilt-Enable fills the common
package variables from the manifest.

Example:

@code
# prebuilt.jam
prebuilt.ID       = windows-x64-msvc-md ;
prebuilt.PACKAGES = zlib libpng libjpeg freetype openssl ;

prebuilt.zlib.LIBS     = zlib ;
prebuilt.zlib.LINKDEPENDS = ;
prebuilt.zlib.INCLUDES = zlib/include ;
prebuilt.zlib.LIBDIR = zlib/lib ;
prebuilt.zlib.BINDIR = zlib/bin ;
prebuilt.zlib.RUNTIME_BIN = zlib/bin/zlib1.dll ;
prebuilt.zlib.VERSION  = 1.3.1 ;

prebuilt.libpng.LIBS      = png16 ;
prebuilt.libpng.DEPENDS   = zlib ;
prebuilt.libpng.LINKDEPENDS = ;
prebuilt.libpng.INCLUDES = libpng/include ;
prebuilt.libpng.LIBDIR = libpng/lib ;
prebuilt.libpng.BINDIR = libpng/bin ;
prebuilt.libpng.RUNTIME_BIN = libpng/bin/libpng16.dll ;
prebuilt.libpng.VERSION   = 1.6.43 ;

prebuilt.libjpeg.LIBS     = jpeg ;
prebuilt.libjpeg.LINKDEPENDS = ;
prebuilt.libjpeg.INCLUDES = libjpeg/include ;
prebuilt.libjpeg.LIBDIR = libjpeg/lib ;
prebuilt.libjpeg.BINDIR = libjpeg/bin ;
prebuilt.libjpeg.RUNTIME_BIN = libjpeg/bin/jpeg.dll ;
prebuilt.libjpeg.VERSION  = 3.0.3 ;

prebuilt.freetype.LIBS    = freetype ;
prebuilt.freetype.DEPENDS = libpng zlib ;
prebuilt.freetype.LINKDEPENDS = ;
prebuilt.freetype.INCLUDES = freetype/include/freetype2 ;
prebuilt.freetype.LIBDIR = freetype/lib ;
prebuilt.freetype.BINDIR = freetype/bin ;
prebuilt.freetype.RUNTIME_BIN = freetype/bin/freetype.dll ;
prebuilt.freetype.VERSION = 2.13.2 ;

prebuilt.openssl.LIBS     = ssl crypto ;
prebuilt.openssl.LINKDEPENDS = ;
prebuilt.openssl.INCLUDES = openssl/include ;
prebuilt.openssl.LIBDIR = openssl/lib ;
prebuilt.openssl.BINDIR = openssl/bin ;
prebuilt.openssl.RUNTIME_BIN = openssl/bin/libssl.dll openssl/bin/libcrypto.dll ;
prebuilt.openssl.SYSLIBS  = crypt32 ws2_32 advapi32 user32 ;
prebuilt.openssl.VERSION  = 3.3.1 ;
@endcode

This example assumes shared libraries with private package dependencies.
For static PNG, use @c prebuilt.libpng.LINKDEPENDS = zlib ; instead.
An empty link interface never falls back to @c DEPENDS. Regenerate bundles
and build configurations when adopting this interface.

A macOS bundle uses a three-part @c prebuilt.ID such as @c macos-arm64-clang.
The Windows @c mdd folder uses @c prebuilt.ID = windows-x64-msvc-mdd and
different files on disk.

@section jam-prebuilt-page-Configure Configure Integration

Every package Configure rule takes the package name:

@verbatim
*-Configure pkg
@endverbatim

It reads the current @c pkg.* flag values and @c pkg.DEPENDS as hints.
If any is set, pkg-config is skipped and direct compiler/linker probes use
those requirements. Only when all five flag values and @c DEPENDS are empty
is pkg-config queried. Its output is probed without additional manually
declared package dependencies. Before this choice, @c Package-Depends reads
only direct dependency declarations. @c Package-Dependencies expands them
only in the direct probe path. pkg-config output and guessed include paths
remain local candidates until a probe succeeds; rejected candidates do not
affect the fallback or the stored package properties. On success the
rule writes the five flags unmerged through @c Package-Set* (@c LIBDIR
still raw, @c LINKFLAGS still extra flags), persists them with
@c Package-Configure, and returns the package name. It does not set
@c pkg.TARGET.

Jamconfigure calls @c Prebuilt-Import root after fetching its selected bundle.
Other callers may import several bundles before enabling packages.
@c Prebuilt-Enable pkg fills still-empty @c pkg.* flag variables when an
imported bundle lists that package, and does the same for its imported dependencies.
It also imports @c pkg.DEPENDS, publishes @c pkg.LINKDEPENDS including empty
lists, and leaves @c pkg.TARGET empty. Configure
probes include dependency requirements without copying them into the package's
own values. @c Package-Configure persists the graph's separate package values,
including dependencies without their own Pt-specific probe.

zlib, png, jpeg and FreeType use independent @c ifs. Each package sets
@c WITH_BUILTIN_xxx from its @c --with-inline-xxx option with @c HasOption.
The probe runs only without that option; the builtin step runs only while
@c WITH_xxx is empty:

@code
Load zlib.jam ;

WITH_BUILTIN_ZLIB = [ HasOption --with-inline-zlib ] ;

if ! $(WITH_BUILTIN_ZLIB)
{
    if $(WITH_PREBUILT)
    {
        Prebuilt-Enable zlib ;
    }

    WITH_ZLIB = [ ZLib-Configure zlib ] ;
}

if ! $(WITH_ZLIB)
{
    WITH_ZLIB = [ Builtin-Configure zlib : $(PT_TOP) src zlib ] ;
}

Package-Status zlib ;
@endcode

@c Package-Status prints whether the package was found, its own usage and
both @c DEPENDS and @c LINKDEPENDS. @c *-Configure and
@c Builtin-Configure persist through @c Package-Configure when the package
was found. A builtin package @c Jamconfigure publishes the six variables,
including @c pkg.TARGET, and both dependency lists. @c WITH_BUILTIN_xxx only records the
@c --with-inline-xxx option; @c WITH_xxx holds the result.

OpenSSL is package @c openssl, mbedTLS is package @c mbedtls. Jamconfigure
selects the Pt-Ssl backend with sequential @c if ! $(WITH_SSL) steps:
@c --with-inline-openssl, @c --with-openssl, @c --with-inline-mbedtls,
@c --with-mbedtls, then default openssl, then default mbedtls, then
@c nossl. Success sets @c WITH_SSL and @c PT_SSL_IMPL.

Consumer Jamfiles do not resolve prebuilt roots themselves. They resolve one exported
package list for includes, defines and linking, then read the accessors:

@code
local deps = [ Package-LinkDependencies libpng libjpeg freetype ] ;

if [ Package-Includes $(deps) ]
{
  SubDirHdrs [ Package-Includes $(deps) ] ;
}

if [ Package-Defines $(deps) ]
{
  SubDirC++Flags [ Package-Defines $(deps) ] ;
}

if [ Package-Target $(deps) ]
{
  LinkLibraries mylib : [ Package-Target $(deps) ] ;
}

LinkLibs  mylib : [ Package-LinkLibs $(deps) ] ;
LinkFlags mylib : [ FLibPath [ Package-LibDir $(deps) ] ]
          [ Package-LinkFlags $(deps) ] ;
@endcode

@c pkg.LIBDIR is raw. The consumer applies @c FLibPath when passing it to
@c LinkFlags.

@c Package-Dependencies returns the inputs and all transitive dependencies,
each package once, with consumers before dependencies. Discovery order breaks
ties; cycles and unknown package names are errors. For PNG and FreeType sharing
zlib, the zlib package is included once after both consumers.
@c Package-LinkDependencies uses only @c LINKDEPENDS with the same ordering
and uniqueness. An empty exported interface stops private link propagation,
but does not remove a package explicitly named as an input or reached through
another exported path. Its exported direct dependencies must also be in
@c DEPENDS. The usage getters
accept package lists and read only their own properties without another graph
walk. They preserve raw argument order and do not deduplicate linker tokens.

For example @c Package-Includes libpng returns only PNG's include paths.
Passing @c [ Package-LinkDependencies libpng ] includes zlib's paths only when
an exported dependency requires zlib. Provider builds and deployment use the
complete graph from @c Package-Dependencies, including private dependencies.
Each package has one selected provider.
Already flattened external pkg-config output is not decomposed into packages;
its embedded dependencies must not also be declared as separate graph edges.

Link lines take @c LIBS, @c SYSLIBS and @c FRAMEWORKS from each package in the
exported link graph.
MSVC OpenSSL still needs @c crypt32 @c ws2_32 @c advapi32 @c user32 on the
line (@c prebuilt.openssl.SYSLIBS).

@c LinkLibraries, @c LinkLibs and @c LinkFlags remain separate rules. Their
toolset-specific ordering still controls the final line, especially when
mixing builtin archives and external libraries or using positional linker flags.

@section jam-prebuilt-page-API Jam Rules

The rules live in @c jam/lib/prebuilt.jam, loaded once per project. The bundle
file is @c prebuilt.jam. Toolset helpers stay in the project:
@c FLinkLibs, @c FIncludes, @c FDefines, @c FLibPath.

- @c Prebuilt-Id ( abi ? ) \n
  Builds the platform folder name from @c TARGET_OS, @c TARGET_OSPLAT and
  @c TOOLSET, with an optional extra suffix such as @c md.

- @c Prebuilt-Exists ( root : version ? ) \n
  Returns @c root when @c root/meta/sha256 exists and, if @c version is
  given, @c meta/version equals it. Empty otherwise. Does not check
  integrity.

- @c Prebuilt-Version ( root ) \n
  Returns the content of @c root/meta/version. Empty when it does not
  exist.

- @c Prebuilt-Fetch-Url ( url : root : headers * ) \n
  Downloads @c url when the remote @c url.sha256 line differs from
  @c root/meta/sha256; a missing @c meta/sha256 always downloads. Replaces
  @c root with the unzipped archive and writes that line to
  @c root/meta/sha256. The downloaded checksum is removed. Returns @c root
  after a download, empty when up to date. @c headers is an optional list
  of @c Name: value lines applied to both downloads of that bundle. Any
  download failure exits. Detects curl and tar itself.

- @c Prebuilt-Import ( root ) \n
  Checks @c meta/format for @c 1, includes the bundle's @c prebuilt.jam and
  assigns @c prebuilt.<pkg>.ROOT to its packages. Supports several bundles;
  repeating an identical root argument does nothing. The caller ensures unique
  package names and imports all required bundles before enabling packages.

- @c Prebuilt-Enable ( pkg ) \n
  Returns @c pkg when an imported bundle lists it, empty otherwise. On
  success fills still-empty @c pkg.INCLUDES, @c pkg.DEFINES,
  @c pkg.LINKLIBS, @c pkg.LIBDIR, @c pkg.LINKFLAGS and @c pkg.DEPENDS
  for it and its imported dependencies, and publishes @c pkg.LINKDEPENDS,
  including empty lists. Preserves already selected providers
  and explicit hints. Leaves @c pkg.TARGET empty.

- @c Prebuilt-Has ( pkg ) \n
  Returns @c pkg when it belongs to an imported bundle, empty otherwise.

- @c Prebuilt-Depends ( packages + ) \n
  Walks @c prebuilt.<pkg>.DEPENDS without duplicates. Named packages first,
  dependencies last.

- @c Prebuilt-IncludeDir ( packages + ) \n
  Only the explicit @c prebuilt.<pkg>.INCLUDES of the named packages,
  resolved relative to each package's bundle root.

- @c Prebuilt-Defines ( packages + ) \n
  @c [ FDefines $(prebuilt.<pkg>.DEFINES) ] for the named packages only.

- @c Prebuilt-LinkLibs ( packages + ) \n
  @c prebuilt.<pkg>.LIBS, @c SYSLIBS and @c FRAMEWORKS of the named
  packages only. Always passed through @c FLinkLibs. Frameworks are
  appended as @c -framework name.

- @c Prebuilt-LibDir ( packages + ) \n
  Only the explicit @c prebuilt.<pkg>.LIBDIR of the named packages,
  resolved relative to each package's bundle root. Used for library search paths
  and library-role deployment. Does not walk dependencies.

- @c Prebuilt-LinkFlags ( packages + ) \n
  Extra flags from @c prebuilt.<pkg>.LINKFLAGS of the named packages
  only. Does not duplicate @c FLibPath; the caller adds that from
  @c LIBDIR.

- @c Prebuilt-Packages \n
  All package names from the imported bundles, in import order.

- @c Prebuilt-BinDir ( packages + ) \n
  All declared binary directories of the named packages.
  Does not walk dependencies.

- @c Prebuilt-Files-Bin ( pkg : directory ) /
  @c Prebuilt-Files-Lib ( pkg : directory ) \n
  All files below one declared source directory, as native paths relative
  to it. The directory must come from the corresponding directory accessor.
  These rules do not walk dependencies.

- @c Prebuilt-Files ( directory ) \n
  All files below @c directory, recursively.

- @c Prebuilt-Runtime-Bin ( pkg : directory ) /
  @c Prebuilt-Runtime-Lib ( pkg : directory ) \n
  Required runtime entries of one package below the chosen declared source
  directory, returned relative to it. These rules do not walk dependencies.

@section jam-prebuilt-page-Deploy Deployment

Prebuilt bundles preserve complete package contents. They do not say how to
install. The manifest lists required runtime libraries in @c RUNTIME_BIN and
@c RUNTIME_LIB, independently of physical directory names.
Programs, scripts, plugins and modules such as the OpenSSL @c ossl-modules/
are not listed.

The project decides what to copy into its build output, what to install, and
with which rules. The consumer does not need to know where a bundle keeps its
files. Iterate each package's declared directories and query its runtime entries
for one directory at a time. Paths keep subdirectories below that source root,
not the package name or a deeper deployer hierarchy.

The root Jamfile keeps its existing @c Pt-CopyFile helper and calls
@c InstallFile directly. For each declared source directory, the caller sets
@c SubDir and passes that directory to the runtime query. The copy and install
rules preserve the returned relative subdirectories.

The following example shows the binary role; library-role deployment uses
@c Prebuilt-LibDir, @c Prebuilt-Runtime-Lib and @c PT_INSTALL_LIBDIR instead.
The project-local copy helper does not belong to the prebuilt module:

@code
Prebuilt-Import $(PT_PREBUILT_ROOT) ;

for local pkg in [ Prebuilt-Packages ]
{
    for local directory in [ Prebuilt-BinDir $(pkg) ]
    {
        SubDir PT_TOP $(directory) ;

        for local file in [ Prebuilt-Runtime-Bin $(pkg) : $(directory) ]
        {
            Pt-CopyFile $(PT_OUTPUT_TARGET) : $(file) ;
            InstallFile $(PT_INSTALL_BINDIR) : $(file) ;
        }
    }
}
@endcode

The copy lets a program run and be debugged from its build output. The existing
copy helper identifies targets by basename, so runtime file names must be unique
across the selected packages, even in different relative subdirectories.
For a smaller set, name the packages directly. To include packages that one of
them depends on, use @c local packages = [ Prebuilt-Depends openssl ] ;.

Deployment follows the complete @c DEPENDS graph, not @c LINKDEPENDS.
Shared PNG and FreeType may omit zlib from their exported link interfaces,
while zlib remains reachable for deployment. Runtime accessors read only
the named package's own role-specific runtime entries and do not expand either graph.
For mixed source/prebuilt providers, resolve the selected provider graph
with @c Package-Dependencies before choosing runtime files from the prebuilt providers.

An application that needs modules, such as OpenSSL providers, finds them with
@c Prebuilt-LibDir and @c Prebuilt-Files, and chooses the destination and search
path itself:

@code
for local directory in [ Prebuilt-LibDir openssl ]
{
    local modules = [ Prebuilt-Files [ FDirName $(directory) ossl-modules ] ] ;
    # Select modules and their installation destination here.
}
@endcode

@note Windows @c mdd is not redistributable. The debug CRT
(@c MSVCP*D.dll, @c VCRUNTIME*D.dll) is not in the Visual C++
redistributable. Release products use @c md. Local debug builds may place
@c mdd DLLs next to the executable.

@section jam-prebuilt-page-Produce Creating Prebuilt Dependencies

A bundle can be written by hand: fill the per-package directories, write
@c prebuilt.jam, write @c meta/version with the value of @c PREBUILT_RELEASE,
and point @c --with-prebuilt at the platform folder under @c prebuilt. Conan
is not required. @c prebuilt.jam is @c KEY = value assignments and is readable
without running Jam.

A generator writes the metadata for an already populated bundle:

- @c meta/format, @c meta/version and @c meta/id, one line each
- All paths explicitly, without assumptions about package directory names
- @c prebuilt.jam: library names to @c prebuilt.<pkg>.LIBS, other
  packages in this bundle to @c prebuilt.<pkg>.DEPENDS, exported link
  dependencies to @c prebuilt.<pkg>.LINKDEPENDS, OS linker names to
  @c prebuilt.<pkg>.SYSLIBS, macOS frameworks to
  @c prebuilt.<pkg>.FRAMEWORKS, every include directory to
  @c prebuilt.<pkg>.INCLUDES, and every library/binary directory to its field
- Explicit @c RUNTIME_BIN and @c RUNTIME_LIB lists, excluding optional modules
- Do not emit @c pkg.INCLUDES / @c pkg.LINKLIBS from the generator;
  @c Prebuilt-Enable fills those from explicit manifest fields
- Windows: two archives, @c windows-x64-msvc-md and @c windows-x64-msvc-mdd
- macOS / Linux: one folder name without a runtime suffix until a second
  variant exists
- Check every declared path and required artifact, @c meta/format,
  @c prebuilt.jam, and absence of absolute machine/cache paths

The Conan generator derives @c LINKDEPENDS from package types and the
@c transitive_libs requirement trait. Explicit link-visibility declarations
take precedence. Otherwise static and header-library providers forward
their required link dependencies, while shared providers do not forward
private dependencies. The generator does not infer linkage from runtime files
or from @c .lib filenames, which can name either static or import libraries.
It emits a @c LINKDEPENDS assignment for every exported package, even when empty.

@subsection jam-prebuilt-page-Conan Independent Conan Extensions

The Pt and dependency recipes publish ordinary Conan metadata. They do not
select the deployer or SDK generators. Install the extensions once in the Conan
home used for exporting; the following examples use PowerShell 7 from the
repository root:

@code
conan config install conan\extensions --target-folder=extensions
@endcode

The installed extensions do not need the Pt checkout for imports. They may also
consume third-party library recipes without modifying them:

- @c jam-prebuilt optionally copies complete host library/header-library package
  trees into @c <deployment-root>/<conan-package-name>. The dictionary
  @c user.jam_deployer:directories may override physical directory names, for
  example @c {"pt":"Pt"}. The deployer reports the copied locations to Conan,
  writes no metadata, excludes build/test requirements, and requires an empty
  destination. The optional @c user.jam_deployer:excludes list contains
  @c shutil.ignore_patterns-style basename patterns applied throughout each
  package tree. Retained symlinks must still have retained targets.
  @c user.jam_deployer:generators_folder selects a relative generator subfolder;
  its top-level directory is reserved against package directory collisions.
  With this setting, @c --output-folder and @c --deployer-folder must name the
  same bundle root. Unsupported package types and collisions are errors.
- @c JamPrebuiltInfo writes the root manifest and @c meta/format, @c meta/id,
  @c meta/version. It requires @c user.prebuilt:root, @c user.prebuilt:id and
  @c user.prebuilt:version.
- @c CpsSpecs writes @c <actual-package-folder>/cps/<CPS-package-name>.cps.
  It requires only @c user.cps:root, not a Jam manifest, identity or release
  version. The dictionary @c user.cps:names selects canonical CPS names by
  Conan reference name; the default is the Conan package name. Names must be
  unique ignoring case.
  Component requirements use Conan names in @c cpp_info and are translated to
  canonical CPS names in the output, independently of physical directory names.
  The Pt export selects @c {"pt":"Pt"}, keeping its Conan reference @c pt while
  writing @c Pt/cps/Pt.cps with the CPS name @c Pt.

The deployer script is @c conan/extensions/deployers/jam-prebuilt.py; the generator
scripts are @c conan/extensions/generators/jam-prebuilt-info.py and
@c conan/extensions/generators/cps-specs.py. Each generator owns its format-specific
validation and output. Their private @c conan/extensions/generators/packages.py
module contains shared package collection, export-name validation, component-name
allocation and artifact lookup.

Both custom generators inspect the actual deployed package folders and
@c cpp_info. They neither copy files nor depend on private deployer state.
The @c user.prebuilt:root and @c user.cps:root settings select their roots
independently; combined SDK exports point both at the same bundle.
The root must be an existing absolute directory containing all exported host
packages and their required artifacts. Undeployed cache paths outside that
directory, absolute/recursive symlinks, escaping paths and missing binaries are errors.
Use @c tools.graph:skip_binaries=False to retain the complete host closure.
Output files are not silently overwritten or merged with earlier exports.

Jam aggregates a package's components. CPS retains them and exposes a default
aggregate component. Component packages must assign their external package
dependencies to components through ordinary @c cpp_info.components[name].requires.
The exporter reports missing assignments rather than copying all package-level
dependencies onto every component. Public compile/link traits determine
@c requires, @c compile_requires and @c link_requires; private shared-library
dependencies become @c dyld_requires. Internal component references remain
component references. Synthetic artifact components inherit only their owning
component's runtime requirements.

Required fields that cannot be represented, including
source/object inputs and unsupported compiler/linker usage, produce errors
instead of incomplete metadata. Windows DLL/import-library names that differ
may require @c dumpbin or @c objdump on the exporting server. Native binaries
must already support relocation; the extensions do not patch load paths.
Jam requires shared/executable linker flags to agree; format-specific checks
are independent, so selecting Jam does not run CPS usage validation.
Jam export rejects control characters and values containing @c $( rather than
allowing Jam variable expansion; other dollar signs remain literal.

@subsection jam-prebuilt-page-ConanConsumers Consumer-selected Deployment

Pt must first exist as a Conan package. @c conan install conan installs its
dependencies, not Pt itself. Build/export Pt with the normal build profile:

@code
conan create conan --version=2.0.0-pre8 `
    -pr:a=conan\profiles\windows-msvc2022-x64 `
    -s:a=build_type=Release -s:a=compiler.runtime_type=Release --build=missing
@endcode

Then export a library-only SDK using the same profile. Its @c !& tool-requirement
pattern supplies CMake to dependency recipes, but not to the current consumer.
Those private dependency build tools are not forwarded to the SDK consumer's
@c MSBuildDeps property sheets. If a consumer explicitly declares its own build
tools, those tools must also be deployed or left out of the metadata-export
consumer. A complete alternative deployer may include build tools as well,
provided their property-sheet paths remain inside the bundle.

@code
$bundle = [IO.Path]::GetFullPath("deploy\sdk")
$export = @(
    "-pr:a=conan\profiles\windows-msvc2022-x64",
    "-s:a=build_type=Release", "-s:a=compiler.runtime_type=Release",
    "--deployer-folder=$bundle", "--output-folder=$bundle",
    "--envs-generation=false", "-c:a=tools.graph:skip_binaries=False",
    "-c=user.prebuilt:root=$bundle",
    "-c=user.cps:root=$bundle",
    '-c=user.cps:names={"pt":"Pt"}',
    "-c=user.prebuilt:id=windows-x64-msvc-md",
    "-c=user.prebuilt:version=2.0.0-pre8"
)
conan install --requires=pt/2.0.0-pre8 @export --deployer=jam-prebuilt `
    -c 'user.jam_deployer:directories={"pt":"Pt"}' `
    -c user.jam_deployer:generators_folder=cmake `
    -g JamPrebuiltInfo -g CpsSpecs -g CMakeDeps -g MSBuildDeps
Copy-Item conan\Pt.props (Join-Path $bundle "Pt.props") -ErrorAction Stop
@endcode

Use the bundle root for @c --output-folder, @c --deployer-folder,
@c user.prebuilt:root and @c user.cps:root. The deployer sets Conan's relative
generator folder to @c cmake while preserving the common output root.
The unchanged CMakeDeps and MSBuildDeps write directly into that subfolder, so
their references to sibling package trees remain relative. Do not select
@c <bundle>/cmake as @c --output-folder or move the generated files afterwards.
Disabling
automatic environment scripts avoids archiving cache-specific build/run paths.
Do not add @c MSBuildToolchain: selecting a compiler is the consumer's choice.

An alternative complete deployer can be selected without changing Pt:

@code
$bundle = [IO.Path]::GetFullPath("deploy\full-sdk")
$export = @(
    "-pr:a=conan\profiles\windows-msvc2022-x64",
    "-s:a=build_type=Release", "-s:a=compiler.runtime_type=Release",
    "--deployer-folder=$bundle", "--output-folder=$bundle",
    "--envs-generation=false", "-c:a=tools.graph:skip_binaries=False",
    "-c=user.prebuilt:root=$bundle",
    "-c=user.cps:root=$bundle",
    '-c=user.cps:names={"pt":"Pt"}',
    "-c=user.prebuilt:id=windows-x64-msvc-md",
    "-c=user.prebuilt:version=2.0.0-pre8"
)
conan install --requires=pt/2.0.0-pre8 @export --deployer=full_deploy `
    -g JamPrebuiltInfo -g CpsSpecs -g CMakeDeps -g MSBuildDeps
@endcode

The deployer must preserve the complete required package data and publish its
deployed folders to Conan. A direct-only or runtime-only deployment that leaves
transitive headers/libraries in the cache does not meet the custom generators'
bundle contract. The Pt recipe and standard generators can still be used
independently against the cache without either custom generator.

The alternative deployer's example leaves standard generator output at the
bundle root. The generator-subfolder setting belongs to @c jam-prebuilt; it is
not interpreted by @c full_deploy.

For the Pt release layout, put the bundle root on @c CMAKE_PREFIX_PATH.
CMake searches its @c cmake subdirectory for @c pt-config.cmake:

@code
find_package(pt CONFIG REQUIRED CONFIGS pt-config.cmake)
target_link_libraries(app PRIVATE pt::Pt-Net)
@endcode

The @c CONFIGS argument selects CMake-script files rather than CPS when the
CMake version supports both. The package name and target namespace retain
Conan's lowercase @c pt default. The base module is @c pt::Pt; other modules
retain names such as @c pt::Pt-System. @c pt::pt selects all Pt components.
With the alternative layout above, the bundle root itself contains the
configuration files and is also a valid prefix.

For Visual Studio, add @c Pt.props from the bundle root through Property
Manager, or import it from the consumer's property-sheet group:

@code
<Import Project="$(PtSdkRoot)\Pt.props" />
@endcode

Here @c PtSdkRoot is a consumer-defined property naming the bundle root, not a
required SDK environment variable. The public @c Pt.props entry imports
@c cmake/conan_pt.props, which selects all Pt components. The standard per-component
@c conan_*.props files remain in @c cmake for narrower selection. Their names and
@c Conan* properties are generator implementation details; consuming them does
not require Conan to be installed. For the alternative layout, import the
generated @c conan_pt.props at the bundle root directly. The public @c Pt.props
template is specific to the release layout with metadata in @c cmake.

Pt's component requirements also import the private dependencies' standard
property sheets. Those sheets supply their runtime binary directories to the
Visual Studio debugger without exposing their private include and link usage
to the application. This does not copy DLLs into the application's output or
installation. Outside the debugger, the consumer must deploy the runtime
libraries or configure the native loader's search path.
Use configuration-compatible Debug/Release and architecture settings.

CPS is a separate discovery mode. Its files stay in each actual package's
@c cps directory and use @c @prefix@ paths with @c cps_path to infer the relocated
bundle root. CPS search is not arbitrarily recursive: with a deep deployer
layout, configure the initial package and dependency search locations explicitly.
The Pt release's @c Pt/cps/Pt.cps follows the Windows-style prefix search
convention. CMake also searches that convention on other platforms; generic
CPS tools may require explicit search configuration. Its canonical package
name is @c Pt, and CMake's CPS integration exposes its component targets in the
@c Pt:: namespace, unlike the CMake-script export's @c pt:: namespace.
Merely changing the case of the filename without changing
the canonical package name is not sufficient.
For a compatible CMake CPS consumer, set @c <package>_DIR to each required
package's actual @c cps directory; do not assume that the bundle root alone
finds every nested package. No absolute exporting-machine paths or discovery
hints are embedded. Conan's standard @c CPSDeps is not used.

@subsection jam-prebuilt-page-ConanReleases Release Workflows

The Pt workflow creates Pt, then installs it as a requirement with the optional
@c jam-prebuilt deployer, @c JamPrebuiltInfo, @c CpsSpecs, @c CMakeDeps and
@c MSBuildDeps. CMake uses the standard package name @c pt; the CPS name mapping
selects @c Pt. The Pt recipe declares no CMake or CPS properties.
The archive contains both packages and selected generator output. CMake and
MSBuild share @c cmake for generated metadata; the workflow copies
@c conan/Pt.props to the bundle root as the public MSBuild entry.
CPS remains below each package. Third-party packages are private,
transitive dependencies of Pt, not independent CMake/MSBuild SDK interfaces.
Their native CMake helper files remain available to CMakeDeps.
@c JamPrebuiltInfo owns bundle metadata, so packaging does not rewrite
@c meta/version.

The dependencies workflow installs @c conan/deps with the @c jam-prebuilt deployer and
@c JamPrebuiltInfo and @c CpsSpecs. It produces no CMake or Visual Studio
integration. Deployment exclusions also omit copied @c cmake and @c CMake
directories, @c *.cmake files and @c CMakeLists.txt files.
Its existing build-tool profiles may still build missing dependency binaries.

Both workflows pin Conan @c 2.35.0. Each archive holds one configuration:
Windows Release/MD and Debug/MDd remain separate. Existing release tags,
checksums, lockfile sidecars and platform matrices remain workflow policy.
The Jam format stays @c 1 and CPS stays @c 0.13.0; there is no old-format fallback.
PkgConfig is not generated.

@subsection jam-prebuilt-page-ConanCombined Combined Project Bundles

A consumer can require Pt and additional projects in one graph. For example,
an application's @c conanfile.txt may contain:

@code
[requires]
pt/2.0.0-pre8
another-project/1.0

[options]
*:shared=True
@endcode

Replace the example additional requirement with an available package. Export
its recipe first if it is local. Resolve compatible versions, options, settings
and ABIs across the combined graph; separate recipes are not merged as files.
Conan can build missing binaries with @c --build=missing using appropriate
build profiles, followed by an SDK export of the existing binaries with the same
profiles.

Install that consumer instead of @c --requires=pt/... using the same export
arguments, optional deployer and generators. Every host library package appears
in the shared manifest; CPS/CMake/Visual Studio retain their individual
packages and components.

@subsection jam-prebuilt-page-Acceptance Build-server Acceptance

After generating bundles on the build server, inspect and consume them after
moving the complete directory and making the original Conan cache unavailable:

- Check Jam includes, link directories, direct/exported dependencies and both
  runtime roles, including packages with multiple declared directories.
- Check that runtime copies preserve only source-root-relative subdirectories
  and report conflicting output files.
- Check Jam-deployer and @c full_deploy layouts with the same generators.
- Check CPS discovery for the initial package and every required package,
  CMake config-package consumption and Visual Studio property-sheet imports.
- Check matching Windows Release/MD and Debug/MDd bundles, DLL/import-library
  associations and native runtime loading.
- Check a combined graph and a dependencies-only archive containing Jam and CPS
  but no CMake or Visual Studio integration.

Source inspection alone does not establish these runtime properties.
