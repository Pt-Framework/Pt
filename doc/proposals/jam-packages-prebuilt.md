---
proposal: jam-packages.md
---

# Prebuilt Packages

A prebuilt bundle supplies compiled headers and libraries for one
platform. `prebuilt.jam` in the bundle root translates the
`prebuilt.*` assignments into the common package variables.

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

`format` is one positive decimal integer. The first value is `1`.
`version` is `major.minor.patch`, the suffix of the release tag
`prebuilt-<version>`. It is the bundle release, not a package version.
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

Bundle-wide variables:

- `prebuilt.VERSION` — format version (must be 1)
- `prebuilt.ID` — same string as the directory and archive name
- `prebuilt.PACKAGES` — list of package names

Per-package variables use the form `prebuilt.<pkg>.<FIELD>`.
Omit empty lists except `LINKDEPENDS`, which is emitted for every package,
including an explicitly empty assignment. Values are names, tokens or paths relative to the
bundle root:

- `prebuilt.<pkg>.LIBS` — library names inside the bundle
- `prebuilt.<pkg>.DEPENDS` — other packages in this bundle
- `prebuilt.<pkg>.LINKDEPENDS`: direct package dependencies exported to link consumers
- `prebuilt.<pkg>.SYSLIBS` — OS linker names (not in the archive)
- `prebuilt.<pkg>.FRAMEWORKS` — macOS framework names
- `prebuilt.<pkg>.DEFINES` — preprocessor tokens
- `prebuilt.<pkg>.INCLUDES` — include paths relative to the bundle root
  (only when not `<pkg>/include`)
- `prebuilt.<pkg>.LIBDIR` — library paths relative to the bundle root
  (only when not `<pkg>/lib`)
- `prebuilt.<pkg>.LINKFLAGS` — extra linker flags
- `prebuilt.<pkg>.RUNTIME` — runtime libraries every application needs, as
  one list of paths relative to the bundle root, written with `/`, for example
  `zlib/bin/zlib1.dll`. The second path element (`bin` or `lib`) is the
  directory role. Plugins and modules are not listed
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
deployer uses the provider's package type and the `transitive_libs` requirement
trait to produce this interface; it does not infer it from `RUNTIME`.
Bundles and configurations must be regenerated when adopting this interface.
An empty link interface does not fall back to the complete dependency graph.

`Prebuilt-Enable` makes the requested package and its bundle dependencies'
own metadata available, preserving already selected providers and explicit
hints. It maps `prebuilt.<pkg>.DEPENDS` to `pkg.DEPENDS` and publishes
`prebuilt.<pkg>.LINKDEPENDS` as `pkg.LINKDEPENDS`, including empty lists.
Consumer Jamfiles call `Package-LinkDependencies` once and use that list for
includes, defines and linking. `Package-Dependencies` resolves the complete
graph for provider builds and deployment. Both return unique,
consumer-before-dependency package lists. The common getters do not expand them again.

Deployment follows the complete `DEPENDS` graph, not `LINKDEPENDS`.
A bundle-only consumer calls `Prebuilt-Depends` to
obtain the closure, then passes it to `Prebuilt-Runtime-Bin` and
`Prebuilt-Runtime-Lib`, which return the runtime files by directory role as
paths relative to that directory. `Prebuilt-Files-Bin` and `Prebuilt-Files-Lib` list all files
of a package for consumers that need modules or plugins. The bundle does not
choose copying into the build output or installation. `Prebuilt-Enable` does not select runtime files.

OpenSSL is one package `openssl`. Its entry is the complete public
usage (libraries `ssl` and `crypto`, extra include or lib paths when
the bundle does not use `openssl/include` and `openssl/lib`). `ssl/`
and `crypto/` may be directories of that package; they are not
packages of their own.

Example:

```jam
# prebuilt.jam
prebuilt.VERSION  = 1 ;
prebuilt.ID       = windows-x64-msvc-md ;
prebuilt.PACKAGES = zlib png jpeg freetype openssl ;

prebuilt.zlib.LIBS     = z ;
prebuilt.zlib.LINKDEPENDS = ;
prebuilt.zlib.VERSION  = 1.3.1 ;
prebuilt.zlib.LICENSE  = Zlib ;

prebuilt.png.LIBS = png16 ;
prebuilt.png.DEPENDS = zlib ;
prebuilt.png.LINKDEPENDS = ;
prebuilt.jpeg.LIBS = jpeg ;
prebuilt.jpeg.LINKDEPENDS = ;
prebuilt.freetype.LIBS = freetype ;
prebuilt.freetype.DEPENDS = png zlib ;
prebuilt.freetype.LINKDEPENDS = ;

prebuilt.openssl.LIBS     = ssl crypto ;
prebuilt.openssl.LINKDEPENDS = ;
prebuilt.openssl.SYSLIBS  = crypt32 ws2_32 advapi32 user32 ;
prebuilt.openssl.VERSION  = 3.3.1 ;
prebuilt.openssl.LICENSE  = OpenSSL ;
```

This example assumes shared libraries with private package dependencies.
A static PNG entry instead exports `prebuilt.png.LINKDEPENDS = zlib ;`.

Directory layout:

```
prebuilt/<id>/
  meta/
    format
    version
    id
  prebuilt.jam
  zlib/
    include/
    lib/
    bin/          # optional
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

`Prebuilt-Import root` binds the bundle. It sets `prebuilt.ROOT`, includes
`prebuilt.jam` from that directory, and checks that `prebuilt.VERSION`
is 1. A missing file or an unsupported version is an `Exit`. The caller
invokes it once when a prebuilt folder is selected. `prebuilt.ROOT` is
internal to `prebuilt.jam` and is not a manifest key.

`Prebuilt-Enable pkg` returns the package name when the loaded bundle lists
the package, empty otherwise. On success it fills only still-empty common
flag variables (already set values, including `-s` overrides, are left
unchanged):

- `pkg.INCLUDES` from its own paths (default `<pkg>/include` plus
  any `prebuilt.<pkg>.INCLUDES`)
- `pkg.DEFINES` from `prebuilt.<pkg>.DEFINES` (via `FDefines`)
- `pkg.LINKLIBS` from `prebuilt.<pkg>.LIBS`, `SYSLIBS` and
  `FRAMEWORKS` (via `FLinkLibs`)
- `pkg.LIBDIR` from its own paths (default `<pkg>/lib` plus any
  `prebuilt.<pkg>.LIBDIR`)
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
`Prebuilt-Includes` and `Prebuilt-LibDir` read only the named packages;
`Prebuilt-Depends` remains the separate bundle walk used by deployment.
All primitives read the bundle bound by `Prebuilt-Import`.
