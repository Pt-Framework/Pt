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
@c prebuilt- prefix). Otherwise configure does not contact the network, so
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
uses the release tag @c PREBUILT_NAME, which is @c prebuilt- followed by
@c PREBUILT_RELEASE (default @c 2026.11.0, so the tag is
@c prebuilt-2026.11.0).
Published tags have the form @c prebuilt-YYYY.MM.N: the month is always two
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
the @c prebuilt- prefix. @c id is the platform folder name.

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

One platform is one directory and one tar.gz archive. Each library lives in its own
subdirectory, named after @c prebuilt.PACKAGES (@c zlib, @c png, @c jpeg,
@c freetype, @c openssl).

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
  png/
    include/png.h
    lib/png16.lib
    bin/libpng16.dll
  jpeg/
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

Default locations, relative to @c prebuilt.ROOT:

- Headers: @c $(pkg)/include
- Libraries: @c $(pkg)/lib
- Binaries: @c $(pkg)/bin

@c prebuilt.<pkg>.INCLUDES is set only when that layout is not enough
(FreeType's @c include/freetype2). Those paths are added to the default
@c $(pkg)/include. The native @c lib/ and @c bin/ directories are kept
complete. There are no version directories and no @c debug/ folder inside
an @c md tree. Library names stay the same for a given platform folder
(@c zlib.lib in both @c md and @c mdd).

The directory can be moved as a whole because it contains no absolute paths.
The project calls @c Prebuilt-Import root once; that rule includes
@c prebuilt.jam from the bundle directory.

@section jam-prebuilt-page-Manifest The prebuilt.jam Manifest

Each bundle contains one Jam data file at @c prebuilt.jam in the bundle
root. It assigns variables only: no rules, no include guard, and no toolset
flags. The rules that use those variables live in @c jam/prebuilt.jam.
Unknown fields are ignored by Jam.

Bundle-wide variables:

- @c prebuilt.VERSION is the file format version. The project requires @c 1.
- @c prebuilt.ID is the same string as the directory and archive name.
- @c prebuilt.PACKAGES lists the package names that have dotted keys.

Per-package variables use the form @c prebuilt.<pkg>.<FIELD>. Omit empty
lists except @c LINKDEPENDS, which is emitted for every package, including
an explicitly empty assignment. Values are names, tokens, or paths relative to @c prebuilt.ROOT,
never raw flags (@c -l, @c -I, @c -D, @c -framework, @c /LIBPATH):

- @c prebuilt.<pkg>.LIBS: library names inside the bundle
  (@c zlib, @c png16, @c ssl @c crypto). Not @c -lssl or @c zlib.lib.
- @c prebuilt.<pkg>.DEPENDS: other packages in this bundle that
  this one needs.
- @c prebuilt.<pkg>.LINKDEPENDS: direct dependencies exported to link consumers.
  Each must also be in @c DEPENDS. Empty means no additional package link requirements.
- @c prebuilt.<pkg>.SYSLIBS: OS linker names that are not in the archive
  (@c crypt32, @c ws2_32). Jam applies @c FLinkLibs.
- @c prebuilt.<pkg>.FRAMEWORKS: macOS framework names.
- @c prebuilt.<pkg>.DEFINES: preprocessor tokens, not @c -D.
- @c prebuilt.<pkg>.INCLUDES: include paths relative to
  @c prebuilt.ROOT, only if not @c $(pkg)/include.
- @c prebuilt.<pkg>.LIBDIR: library paths relative to
  @c prebuilt.ROOT, only if not @c $(pkg)/lib.
- @c prebuilt.<pkg>.LINKFLAGS: extra linker flags.
- @c prebuilt.<pkg>.RUNTIME: runtime libraries every application needs, as
  one list of paths relative to @c prebuilt.ROOT written with @c /, for example
  @c zlib/bin/zlib1.dll or @c zlib/lib/libz.so.1. The second path element
  (@c bin or @c lib) is the directory role. Omit it for static packages.
  Programs, plugins and modules do not belong here.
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

@c Prebuilt-Enable imports the own metadata of a package and its bundle
dependencies. It maps @c DEPENDS onto the common package interface without
flattening the graph, and publishes @c LINKDEPENDS as @c pkg.LINKDEPENDS.
Already selected providers and explicit usage hints are
preserved. If png is in the bundle, zlib is in the bundle too. There are no
version ranges or searches for a package outside the bundle.

The file does not set @c pkg.INCLUDES. @c Prebuilt-Enable fills the common
package variables from the manifest.

Example:

@code
# prebuilt.jam
prebuilt.VERSION  = 1 ;
prebuilt.ID       = windows-x64-msvc-md ;
prebuilt.PACKAGES = zlib png jpeg freetype openssl ;

prebuilt.zlib.LIBS     = zlib ;
prebuilt.zlib.LINKDEPENDS = ;
prebuilt.zlib.VERSION  = 1.3.1 ;

prebuilt.png.LIBS      = png16 ;
prebuilt.png.DEPENDS   = zlib ;
prebuilt.png.LINKDEPENDS = ;
prebuilt.png.VERSION   = 1.6.43 ;

prebuilt.jpeg.LIBS     = jpeg ;
prebuilt.jpeg.LINKDEPENDS = ;
prebuilt.jpeg.VERSION  = 3.0.3 ;

prebuilt.freetype.LIBS    = freetype ;
prebuilt.freetype.DEPENDS = png zlib ;
prebuilt.freetype.LINKDEPENDS = ;
prebuilt.freetype.VERSION = 2.13.2 ;

prebuilt.openssl.LIBS     = ssl crypto ;
prebuilt.openssl.LINKDEPENDS = ;
prebuilt.openssl.SYSLIBS  = crypt32 ws2_32 advapi32 user32 ;
prebuilt.openssl.VERSION  = 3.3.1 ;
@endcode

This example assumes shared libraries with private package dependencies.
For static PNG, use @c prebuilt.png.LINKDEPENDS = zlib ; instead.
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

Jamconfigure calls @c Prebuilt-Import root once after fetch. That binds the
bundle. @c Prebuilt-Enable pkg fills still-empty @c pkg.* flag variables when
the bundle lists that package, and does the same for its bundle dependencies.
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

Consumer Jamfiles do not mention @c prebuilt.ROOT. They resolve one exported
package list for includes, defines and linking, then read the accessors:

@code
local deps = [ Package-LinkDependencies png jpeg freetype ] ;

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

For example @c Package-Includes png returns only PNG's include paths.
Passing @c [ Package-LinkDependencies png ] includes zlib's paths only when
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

The rules live in @c jam/prebuilt.jam, loaded once per project. The bundle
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
  Binds the bundle at @c root, sets @c prebuilt.ROOT, includes @c prebuilt.jam,
  and exits if @c prebuilt.VERSION is not @c 1. The caller invokes this once
  when a prebuilt folder is selected.

- @c Prebuilt-Enable ( pkg ) \n
  Returns @c pkg when the loaded bundle lists it, empty otherwise. On
  success fills still-empty @c pkg.INCLUDES, @c pkg.DEFINES,
  @c pkg.LINKLIBS, @c pkg.LIBDIR, @c pkg.LINKFLAGS and @c pkg.DEPENDS
  for it and its bundle dependencies, and publishes @c pkg.LINKDEPENDS,
  including empty lists. Preserves already selected providers
  and explicit hints. Leaves @c pkg.TARGET empty.

- @c Prebuilt-Has ( pkg ) \n
  Returns @c pkg when it is listed in @c prebuilt.PACKAGES, empty
  otherwise.

- @c Prebuilt-Depends ( packages + ) \n
  Walks @c prebuilt.<pkg>.DEPENDS without duplicates. Named packages first,
  dependencies last.

- @c Prebuilt-Includes ( packages + ) \n
  Own include directories of the named packages only.
  Always @c $(prebuilt.ROOT)/$(pkg)/include, plus
  @c prebuilt.<pkg>.INCLUDES when set.

- @c Prebuilt-Defines ( packages + ) \n
  @c [ FDefines $(prebuilt.<pkg>.DEFINES) ] for the named packages only.

- @c Prebuilt-LinkLibs ( packages + ) \n
  @c prebuilt.<pkg>.LIBS, @c SYSLIBS and @c FRAMEWORKS of the named
  packages only. Always passed through @c FLinkLibs. Frameworks are
  appended as @c -framework name.

- @c Prebuilt-LibDir ( packages + ) \n
  Always @c $(prebuilt.ROOT)/$(pkg)/lib, plus @c prebuilt.<pkg>.LIBDIR
  when set, for the named packages only.

- @c Prebuilt-LinkFlags ( packages + ) \n
  Extra flags from @c prebuilt.<pkg>.LINKFLAGS of the named packages
  only. Does not duplicate @c FLibPath; the caller adds that from
  @c LIBDIR.

- @c Prebuilt-Packages \n
  All package names exported by the bundle (@c prebuilt.PACKAGES).

- @c Prebuilt-Bin ( packages + ) / @c Prebuilt-Lib ( packages + ) \n
  The native @c bin/ or @c lib/ directory of each named package. These rules
  do not walk dependencies. @c Prebuilt-LibDir returns the link search paths
  instead.

- @c Prebuilt-Files-Bin ( pkg ) / @c Prebuilt-Files-Lib ( pkg ) \n
  All files below the native @c bin/ or @c lib/ directory of one package,
  as native paths relative to it. These rules do not walk dependencies.

- @c Prebuilt-Files ( directory ) \n
  All files below @c directory, recursively.

- @c Prebuilt-Runtime-Bin ( packages + ) / @c Prebuilt-Runtime-Lib ( packages + ) \n
  The @c prebuilt.<pkg>.RUNTIME entries of the named packages that live in
  @c bin/ or @c lib/, as native paths relative to that directory. These rules
  do not walk dependencies.

@section jam-prebuilt-page-Deploy Deployment

Prebuilt bundles keep complete native @c bin/ and @c lib/ directories. They do
not say how to install. The manifest only lists, per package, the runtime
libraries that every application needs (@c RUNTIME) as one list.
Programs, scripts, plugins and modules such as the OpenSSL @c ossl-modules/
are not listed.

The project decides what to copy into its build output, what to install, and
with which rules. The consumer does not need to know where a bundle keeps its
files. @c Prebuilt-Runtime-Bin and @c Prebuilt-Runtime-Lib split the list by
directory role and accept several packages. The files are relative to that
directory, so they keep their subdirectories but not the package path. A
@c SubDir on it lets @c File and @c InstallFile find them:

@code
Prebuilt-Import $(PT_PREBUILT_ROOT) ;

for local pkg in [ Prebuilt-Packages ]
{
    SubDir PT_TOP [ Prebuilt-Bin $(pkg) ] ;

    for local file in [ Prebuilt-Runtime-Bin $(pkg) ]
    {
        Pt-CopyFile $(PT_OUTPUT_TARGET) : $(file) ;
        InstallFile $(PT_INSTALL_BINDIR) : $(file) ;
    }

    SubDir PT_TOP [ Prebuilt-Lib $(pkg) ] ;

    for local file in [ Prebuilt-Runtime-Lib $(pkg) ]
    {
        Pt-CopyFile $(PT_OUTPUT_TARGET) : $(file) ;
        InstallFile $(PT_INSTALL_LIBDIR) : $(file) ;
    }
}
@endcode

The copy lets a program run and be debugged from its build output. File names
must be unique across the listed packages, because they end up in the same
directory. For a smaller set, name the packages directly. To include packages
that one of them depends on, use @c local packages = [ Prebuilt-Depends openssl ] ;.

Deployment follows the complete @c DEPENDS graph, not @c LINKDEPENDS.
Shared PNG and FreeType may omit zlib from their exported link interfaces,
while zlib remains reachable for deployment. Runtime accessors read only
the named packages' own @c RUNTIME entries and do not expand either graph.
For mixed source/prebuilt providers, resolve the selected provider graph
with @c Package-Dependencies before choosing runtime files from the prebuilt providers.

An application that needs modules, such as OpenSSL providers, finds them with
@c Prebuilt-Lib and @c Prebuilt-Files, and chooses the destination and search
path itself:

@code
local modules = [ Prebuilt-Files [ FDirName [ Prebuilt-Lib openssl ] ossl-modules ] ] ;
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

A generator, including one driven by Conan in CI, writes the same layout:

- @c meta/format, @c meta/version and @c meta/id, one line each
- One directory per package: @c $(pkg)/include, @c $(pkg)/lib, @c $(pkg)/bin
- @c prebuilt.jam: library names to @c prebuilt.<pkg>.LIBS, other
  packages in this bundle to @c prebuilt.<pkg>.DEPENDS, exported link
  dependencies to @c prebuilt.<pkg>.LINKDEPENDS, OS linker names to
  @c prebuilt.<pkg>.SYSLIBS, macOS frameworks to
  @c prebuilt.<pkg>.FRAMEWORKS, extra include dirs to
  @c prebuilt.<pkg>.INCLUDES
- Complete @c lib/ and @c bin/ directories, without sorting or moving files
- Do not emit @c pkg.INCLUDES / @c pkg.LINKLIBS from the generator;
  @c Prebuilt-Enable fills those from the layout
- Windows: two archives, @c windows-x64-msvc-md and @c windows-x64-msvc-mdd
- macOS / Linux: one folder name without a runtime suffix until a second
  variant exists
- Check: @c zlib/include/zlib.h, @c zlib/lib/zlib.lib or @c libz.a, @c bin/
  when shared, @c meta/format, @c prebuilt.jam, no version directories,
  no absolute machine paths

The Conan deployer derives @c LINKDEPENDS from package types and the
@c transitive_libs requirement trait. Explicit link-visibility declarations
take precedence. Otherwise static and header-library providers forward
their required link dependencies, while shared providers do not forward
private dependencies. The generator does not infer linkage from @c RUNTIME
or from @c .lib filenames, which can name either static or import libraries.
It emits a @c LINKDEPENDS assignment for every exported package, even when empty.
