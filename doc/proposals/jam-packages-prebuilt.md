---
proposal: jam-packages.md
---

# Prebuilt Packages

A prebuilt bundle supplies compiled headers and libraries for one
platform and configuration. The project-side `jam/lib/prebuilt.jam` translates
the bundle's `prebuilt.*` assignments into the common package variables.
Package identities and directory names are independent.

## Bundle metadata {#metadata}

Each bundle has a `meta/` directory. The files are one line each, so a
shell or Jam can read them without a parser. `format` and `version`
use the same grammar as `jam/meta`.

```text
prebuilt/<id>/
  meta/
    format
    version
    id
    sha256
  prebuilt.jam
```

`format` is one positive decimal integer. Its value is `1` and it is the
only format version, covering the bundle layout and its Jam manifest.
`version` is the bundle release, not a package version. Dependency releases use
CalVer and Pt releases use the Pt version, including any prerelease suffix.
`id` is the platform tuple and the archive name.

`sha256` is one line, the SHA-256 of `<id>.tar.gz`. The release
publishes that line as `<id>.tar.gz.sha256`. It is not inside the
archive. A download compares the remote line with `meta/sha256`. When
they differ, the archive is fetched and the remote line is written to
`meta/sha256`. There is no local hash tool and no file beside the
tuple directory.

The published archive contains `format`, `version` and `id`. It does
not contain `sha256`. There is no `contents` inventory. The bundle is
replaced as a whole, so the archive digest is the freshness check.

## Package file {#manifest}

The file `prebuilt.jam` contains only assignments. It has no rules,
no include guard and no toolset flags. Unknown fields are ignored by
Jam.

Bundle-wide variables, local to each import:

- `prebuilt.ID` - platform/bundle identity, also used for archive names
- `prebuilt.PACKAGES` - logical package names, independent of physical paths

Per-package variables use the form `prebuilt.<pkg>.<FIELD>`.
Omit empty lists except `LINKDEPENDS`, which is emitted for every package,
including an explicitly empty assignment. Values are names, tokens or paths relative to the
bundle root:

- `prebuilt.<pkg>.LIBS` — library names inside the bundle
- `prebuilt.<pkg>.DEPENDS` - direct dependencies, including packages from
  other imported bundles
- `prebuilt.<pkg>.LINKDEPENDS`: direct package dependencies exported to link consumers
- `prebuilt.<pkg>.SYSLIBS` — OS linker names (not in the archive)
- `prebuilt.<pkg>.FRAMEWORKS` — macOS framework names
- `prebuilt.<pkg>.DEFINES` — preprocessor tokens
- `prebuilt.<pkg>.INCLUDES` - all include paths relative to the bundle root
- `prebuilt.<pkg>.LIBDIR` - all library search/source paths relative to the bundle root
- `prebuilt.<pkg>.BINDIR` - all binary source paths relative to the bundle root
- `prebuilt.<pkg>.LINKFLAGS` — extra linker flags
- `prebuilt.<pkg>.RUNTIME_BIN` - required runtime libraries in the binary role,
  as bundle-relative paths
- `prebuilt.<pkg>.RUNTIME_LIB` - required runtime libraries in the library role,
  as bundle-relative paths
- `prebuilt.<pkg>.VERSION` — version string

Optional fields (ignored by Jam, available for other tools):

- `prebuilt.<pkg>.LICENSE` — SPDX identifier
- `prebuilt.<pkg>.URL` — upstream URL
- `prebuilt.<pkg>.SHA256` — checksum of key artifacts
- any other `prebuilt.<pkg>.*` key

Each package entry contains its own usage: `LIBS`, `SYSLIBS`, `FRAMEWORKS`,
`DEFINES`, paths and `LINKFLAGS`. Dependencies are separate package names
in `DEPENDS`, not copied libraries or flags. Exported link dependencies are
separate names in `LINKDEPENDS` and must also belong to `DEPENDS`. Both shared and static entries
follow this contract. OpenSSL's `ssl` and `crypto` remain two libraries of
one package, not two package dependencies.

Static providers export their required link dependencies. Shared providers
export only consumer-visible link requirements, usually none. The Conan
generator uses the provider's package type and the `transitive_libs` requirement
trait to produce this interface; it does not infer linkage from runtime files.
Bundles and configurations must be regenerated when adopting this interface.
An empty link interface does not fall back to the complete dependency graph.

`Prebuilt-Enable` makes the requested package and its imported dependencies'
own metadata available, preserving already selected providers and explicit
hints. It maps `prebuilt.<pkg>.DEPENDS` to `pkg.DEPENDS` and publishes
`prebuilt.<pkg>.LINKDEPENDS` as `pkg.LINKDEPENDS`, including empty lists.
Consumer Jamfiles call `Package-LinkDependencies` once and use that list for
includes, defines and linking. `Package-Dependencies` resolves the complete
graph for provider builds and deployment. Both return unique,
consumer-before-dependency package lists. The common getters do not expand them again.

Deployment follows the complete `DEPENDS` graph, not `LINKDEPENDS`.
A bundle-only consumer calls `Prebuilt-Depends` to
obtain the closure, then iterates each package's `Prebuilt-BinDir` and `Prebuilt-LibDir`
directories. `Prebuilt-Runtime-Bin pkg : directory` and
`Prebuilt-Runtime-Lib pkg : directory` return runtime files relative to the
selected declared source directory. `Prebuilt-Files-Bin pkg : directory` and
`Prebuilt-Files-Lib pkg : directory` include modules and plugins. The bundle does not
choose copying into the build output or installation. `Prebuilt-Enable` does not select runtime files.

OpenSSL is one package `openssl`. Its entry is the complete public
usage (libraries `ssl` and `crypto`, and all declared include and library paths). `ssl/`
and `crypto/` may be directories of that package; they are not
packages of their own.

Example:

```jam
# prebuilt.jam
prebuilt.ID       = windows-x64-msvc-md ;
prebuilt.PACKAGES = zlib libpng libjpeg freetype openssl ;

prebuilt.zlib.LIBS     = z ;
prebuilt.zlib.LINKDEPENDS = ;
prebuilt.zlib.INCLUDES = host/zlib/headers ;
prebuilt.zlib.LIBDIR = host/zlib/libraries ;
prebuilt.zlib.BINDIR = host/zlib/runtime ;
prebuilt.zlib.RUNTIME_BIN = host/zlib/runtime/zlib1.dll ;
prebuilt.zlib.VERSION  = 1.3.1 ;
prebuilt.zlib.LICENSE  = Zlib ;

prebuilt.libpng.LIBS = png16 ;
prebuilt.libpng.DEPENDS = zlib ;
prebuilt.libpng.LINKDEPENDS = ;
prebuilt.libpng.INCLUDES = libpng/include ;
prebuilt.libpng.LIBDIR = libpng/lib ;
prebuilt.libpng.BINDIR = libpng/bin ;
prebuilt.libpng.RUNTIME_BIN = libpng/bin/libpng16.dll ;
prebuilt.libjpeg.LIBS = jpeg ;
prebuilt.libjpeg.LINKDEPENDS = ;
prebuilt.libjpeg.INCLUDES = libjpeg/include ;
prebuilt.libjpeg.LIBDIR = libjpeg/lib ;
prebuilt.libjpeg.BINDIR = libjpeg/bin ;
prebuilt.libjpeg.RUNTIME_BIN = libjpeg/bin/jpeg.dll ;
prebuilt.freetype.LIBS = freetype ;
prebuilt.freetype.DEPENDS = libpng zlib ;
prebuilt.freetype.LINKDEPENDS = ;
prebuilt.freetype.INCLUDES = freetype/include/freetype2 ;
prebuilt.freetype.LIBDIR = freetype/lib ;
prebuilt.freetype.BINDIR = freetype/bin ;
prebuilt.freetype.RUNTIME_BIN = freetype/bin/freetype.dll ;

prebuilt.openssl.LIBS     = ssl crypto ;
prebuilt.openssl.LINKDEPENDS = ;
prebuilt.openssl.INCLUDES = openssl/include ;
prebuilt.openssl.LIBDIR = openssl/lib ;
prebuilt.openssl.BINDIR = openssl/bin ;
prebuilt.openssl.RUNTIME_BIN = openssl/bin/libssl.dll openssl/bin/libcrypto.dll ;
prebuilt.openssl.SYSLIBS  = crypt32 ws2_32 advapi32 user32 ;
prebuilt.openssl.VERSION  = 3.3.1 ;
prebuilt.openssl.LICENSE  = OpenSSL ;
```

This example assumes shared libraries with private package dependencies.
A static PNG entry instead exports `prebuilt.libpng.LINKDEPENDS = zlib ;`.

Directory layout:

```
prebuilt/<id>/
  meta/
    format
    version
    id
  prebuilt.jam
  host/zlib/
    headers/
    libraries/
    runtime/
  openssl/
    include/
    lib/
    bin/
```

## Use {#use}

`prebuilt.jam` provides:

```
Prebuilt-Import root
Prebuilt-Enable pkg
```

`Prebuilt-Import root` checks that the bundle's `meta/format` is 1, includes
`prebuilt.jam` from that directory, and registers its packages. Repeating an
import with an identical root argument does nothing. Each package receives
`prebuilt.<pkg>.ROOT`, which is importer state, not a manifest key.
`Prebuilt-Packages` returns the packages from all imported bundles in import
order. The manifest's `prebuilt.ID` and `prebuilt.PACKAGES` apply only during
that import.

Import all required bundles before enabling packages. Dependencies can refer
to packages from another imported bundle. The caller supplies compatible
bundles with unique package names and the correct import order; the importer
does not validate package collisions, dependency completeness or ABI
compatibility.

`Prebuilt-Enable pkg` returns the package name when an imported bundle lists
the package, empty otherwise. On success it fills only still-empty common
flag variables (already set values, including `-s` overrides, are left
unchanged):

- `pkg.INCLUDES` from its explicit `prebuilt.<pkg>.INCLUDES`
- `pkg.DEFINES` from `prebuilt.<pkg>.DEFINES` (via `FDefines`)
- `pkg.LINKLIBS` from `prebuilt.<pkg>.LIBS`, `SYSLIBS` and
  `FRAMEWORKS` (via `FLinkLibs`)
- `pkg.LIBDIR` from its explicit `prebuilt.<pkg>.LIBDIR`
- `pkg.LINKFLAGS` from `prebuilt.<pkg>.LINKFLAGS`
- `pkg.DEPENDS` from `prebuilt.<pkg>.DEPENDS`
- publishes `pkg.LINKDEPENDS` from `prebuilt.<pkg>.LINKDEPENDS`, including empty lists
- leaves `pkg.TARGET` empty

`Prebuilt-Enable` prints nothing. Filling hints is not a find. The
following `*-Configure` decides the find.

The fill is done through the `Package-Set*` accessors, but only when
the corresponding usage or `DEPENDS` variable is still empty. `LINKDEPENDS`
is published as the selected bundle provider's interface, including empty lists.
This also runs for bundle
dependencies without their own Pt-specific Configure rule. Own usage is not
overwritten for selected builtin or successfully configured packages.
`Prebuilt-IncludeDir` and `Prebuilt-LibDir` read only the named packages;
`Prebuilt-Depends` remains the separate bundle walk used by deployment.
Paths use the root of their owning package, including components and
dependencies supplied by another imported bundle.

No path is inferred from a package name. Empty path lists remain empty.
All path fields use `/`, are relative to the bundle root, and cannot escape it.
Runtime roles are explicit, not encoded in a particular path segment.
Multiple source directories are supported; consumers preserve file paths below
the selected source directory, not the bundle's parent directory hierarchy.

## Conan integration {#conan}

Recipes publish ordinary package metadata without selecting export policy.
The installable `conan/extensions` directory provides the optional
`jam-prebuilt` deployer, the `JamPrebuiltInfo` generator and the `CpsSpecs` generator.
The deployer copies full native package trees, converts safe internal symlinks
to relative links and publishes deployed package folders to Conan. Its directory
mapping affects physical paths only.
Optional `user.jam_deployer:excludes` basename patterns omit package files and
directories during copying; retained symlinks must have retained targets.
`user.jam_deployer:generators_folder` selects a relative generator subfolder.
Its first path component is reserved against package directory collisions.
When set, the output and deployer roots must agree, preserving the common
base Conan uses for relocatable standard-generator paths.

The generators use actual deployed folders and `cpp_info`, not private deployer
state. `user.prebuilt:root` and `user.cps:root` select their export roots
independently; combined exports point both at the same bundle. They neither
copy packages nor accept undeployed cache paths outside that root. Complete
alternative deployers may be used. Build tools and test requirements are not
Jam/CPS library package entries.

`JamPrebuiltInfo` owns `prebuilt.jam` and `meta/format`, `meta/id`, `meta/version`;
identity and release version come from `user.prebuilt:id` and
`user.prebuilt:version`. Jam export rejects control characters and values
containing `$(`; other dollar signs remain literal.
`CpsSpecs` writes CPS under each actual package's
`cps` directory, with prefix-relative paths and preserved components. Initial
and dependency CPS discovery locations are consumer configuration when the
selected layout is not covered by the consumer's normal search rules.
The optional `user.cps:names` mapping selects the canonical package name
and filename independently of the Conan reference. The Pt export maps `pt` to
`Pt` and writes `Pt/cps/Pt.cps`
with canonical name `Pt`, while the Conan package remains `pt`. References are
translated from Conan names to canonical CPS names.

Component packages assign external dependencies with ordinary component
`requires` metadata. Missing package assignments are errors. CPS applies
public compile/link traits to external component references and records
private shared-library dependencies as `dyld_requires`. These edges belong
only to the declaring component and its own synthetic artifacts, not every
component or its internal prerequisites. Flat packages retain their complete
direct dependency mapping.

Each generator owns its format-specific validation and document construction.
The private `conan/extensions/generators/packages.py` module shares package
collection, export-name validation, component-name allocation and artifact
lookup. CPS does not depend on Jam metadata
or Jam-specific configuration.

The Pt release selects both custom generators and unchanged standard
`CMakeDeps` and `MSBuildDeps`. CMake retains the standard package name `pt`
and target namespace `pt::`. The Pt recipe contains no CMake or CPS properties;
the CPS name mapping belongs to export configuration.
The standard generators' shared folder is `cmake` below
the bundle root. The deployer sets the relative Conan generator folder rather
than changing the common output root or moving generated files afterwards.
The workflow copies `conan/Pt.props` to the bundle root as the public entry
importing `cmake/conan_pt.props`. Standard generator files and variables keep their
Conan names. Consumers need no Conan installation.

Pt publishes `pt-config.cmake`, the base target `pt::Pt`, module targets such as
`pt::Pt-System`, and the aggregate `pt::pt`. CMake consumers set the bundle
root as `CMAKE_PREFIX_PATH` and use
`find_package(pt CONFIG REQUIRED CONFIGS pt-config.cmake)` to select the
CMake-script export rather than CPS. CPS retains the canonical name `Pt` and
uses the `Pt::` namespace in CMake. MSBuild consumers import `Pt.props` from the
bundle root.
Component requirements bring private dependency runtime directories into the
standard debugger environment without turning those packages into direct
consumer include/link interfaces. Copying runtime files remains consumer
deployment policy.

The dependency release selects `JamPrebuiltInfo` and `CpsSpecs` only, with no
CMake or MSBuild integration. Its deployment excludes copied CMake directories,
`*.cmake` and `CMakeLists.txt`; the Pt release retains those native helpers.
The Windows profile supplies CMake through `!&: cmake/[>=3.31]`,
excluding the current consumer. Build and SDK export use the same profile;
private dependency build tools are not forwarded to the SDK consumer's
MSBuildDeps property sheets. Automatic environment script generation is disabled
for bundle exports.

Unsupported usage requirements and ambiguous/missing artifacts are errors.
Destination collisions are errors; existing exports are not incrementally
merged. These contracts retain format version `1` and CPS version `0.13.0`
without compatibility fallbacks.
