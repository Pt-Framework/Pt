---
proposal: jam-packages.md
---

# Package Interface

Source packages and prebuilt packages share one variable interface.
A package name `pkg` exposes these variables:

- `pkg.INCLUDES`
- `pkg.DEFINES`
- `pkg.LINKLIBS`
- `pkg.LIBDIR`
- `pkg.LINKFLAGS`
- `pkg.TARGET`
- `pkg.DEPENDS`
- `pkg.LINKDEPENDS`

The six usage variables describe the package itself. `DEPENDS` lists
direct package dependencies by package name, not by library target.
`LINKDEPENDS` lists the direct dependencies exported to link consumers.
Consumer Jamfiles use `Package-LinkDependencies` for both compilation and
linking. `Package-Dependencies` resolves the complete graph for provider builds
and deployment. Package-specific `*-Configure` rules stay ignorant of
whether the values came from a user, a prebuilt bundle, a source tree,
or a system probe.

Prebuilt and system packages fill the flag variables and leave
`TARGET` empty. A source package fills `TARGET` with its Jam library
target and usually `INCLUDES`. Dependencies are referenced through
`DEPENDS`; their flags and targets are never copied into this package.

A non-empty `pkg.TARGET` means the package is builtin (source-built).
Prebuilt and system leave `TARGET` empty.

## Variables {#variables}

The common variables are dotted: `$(pkg.INCLUDES)`, `$(pkg.DEFINES)`,
`$(pkg.LINKLIBS)`, `$(pkg.LIBDIR)`, `$(pkg.LINKFLAGS)`, `$(pkg.TARGET)`,
`$(pkg.DEPENDS)` and `$(pkg.LINKDEPENDS)`.

`pkg.TARGET` is the Jam target name of a source-built library. Empty
when the package is prebuilt or system. Consumers call `LinkLibraries`
with that name when it is set. They also apply `LINKLIBS`, `FLibPath`
of `LIBDIR`, and `LINKFLAGS`.

`pkg.INCLUDES` is raw include directories. `pkg.DEFINES` is formatted
compiler flags (`-DFOO=1` / `/DFOO=1`), the result of `FDefines`.
The manifest stores raw tokens (`FOO=1`); `Prebuilt-Enable` converts them
with `FDefines` when filling `pkg.DEFINES`. `pkg.LINKLIBS` is
link-library flags. `pkg.LIBDIR` is raw library search directories.
`pkg.LINKFLAGS` is extra linker flags. Empty lists are omitted:
`SubDirHdrs` and `SubDirCcFlags` run only when the package supplied
includes or defines.

A consumer applies the variables with the ordinary Jam rules:

```
local deps = [ Package-LinkDependencies png jpeg freetype ] ;

if [ Package-Includes $(deps) ]
{
    SubDirHdrs [ Package-Includes $(deps) ] ;
}

if [ Package-Defines $(deps) ]
{
    SubDirCcFlags [ Package-Defines $(deps) ] ;
}

if [ Package-Target $(deps) ]
{
    LinkLibraries tgt : [ Package-Target $(deps) ] ;
}

LinkLibs  tgt : [ Package-LinkLibs $(deps) ] ;
LinkFlags tgt : [ FLibPath [ Package-LibDir $(deps) ] ]
                [ Package-LinkFlags $(deps) ] ;
```

C targets use `SubDirCcFlags`. C++ targets use `SubDirC++Flags`.

Consumers, user overrides and Configure rules use only the dotted form.
The former five-tuple names (`ZLIB_*`, `PNG_*`, `JPEG_*`, `FREETYPE_*`,
`SSL_*`) are not produced and are not read.

`package.jam` provides accessors so callers do not spell the dotted
names by hand:

```
Package-Depends packages *
Package-Dependencies packages *
Package-LinkDepends packages *
Package-LinkDependencies packages *
Package-Includes packages *
Package-Defines packages *
Package-LinkLibs packages *
Package-LibDir packages *
Package-LinkFlags packages *
Package-Target packages *

Package-SetIncludes pkg : values *
Package-SetDefines pkg : values *
Package-SetLinkLibs pkg : values *
Package-SetLibDir pkg : values *
Package-SetLinkFlags pkg : values *
Package-SetTarget pkg : values *
Package-SetDepends pkg : packages *
Package-SetLinkDepends pkg : packages *
```

`Package-Depends` reads only the named packages' direct `DEPENDS` declarations.
It does not include the input packages, traverse the graph, validate package
names, or remove repeated dependency values from different declarations.
Configure rules can use it to inspect hints without resolving dependencies.

`Package-Dependencies` returns the inputs and all transitive dependencies,
each package once, with every consumer before its dependencies. Discovery
order breaks ties. Unknown package names and cycles are errors. An empty
input returns an empty list. A package is known when it has usage,
dependencies, or a found flag; `Package-Configure` also supports packages
with no usage requirements. The rule does not choose providers or versions.

`Package-LinkDepends` reads only the named packages' direct `LINKDEPENDS`.
`Package-LinkDependencies` returns the inputs and their transitive exported
link dependencies with the same unique, consumer-before-dependency ordering.
Every exported direct link dependency must also be in that package's
`DEPENDS`. Unknown packages and cycles are errors. An empty `LINKDEPENDS`
does not forward `DEPENDS`; a package explicitly named as an input remains
in the result.

The provider publishes its link interface. A static library exports the
dependencies required to resolve its objects. A shared library exports
only dependencies that its consumers must additionally link, for example
because public inline code uses them. Its private dependencies remain in
`DEPENDS` for the provider's own compilation and deployment, but not in
`LINKDEPENDS`. Consumer Jamfiles apply includes and defines from the same
exported package list as the link requirements, not from the complete graph.
A static PNG provider therefore exports zlib; a shared PNG provider
normally does not. A different static path to zlib still retains zlib once
in the consumer's link list. Linkage is not inferred from `TARGET`, file
extensions or runtime files.

Usage getters concatenate only the named packages' own values in list order.
They ignore repeated package names, do not traverse dependencies, and do not
deduplicate or reorder raw linker tokens. Setters replace the list. Direct
assignment to the dotted variables remains valid. One provider is selected
per package and configuration; aliases of the same library are not inferred.
An opaque, already flattened pkg-config result remains ordered external
usage and must not also declare the dependencies already embedded in it.

This interface does not merge `LinkLibraries`, `LinkLibs` and `LinkFlags`.
Their toolset-specific output order still determines the final link line.

`package.jam` also provides:

```
Package-Status pkg
Package-Configure pkg
```

`Package-Status` is the detail primitive. It prints whether the package
was found, then its own usage, `DEPENDS` and `LINKDEPENDS` via `EchoOption`, including empty
lists. The found line is `yes` after `Package-Configure`, otherwise
`no`, and shows `pkg.FOUND` in its bracket like every other line. The
configure run calls it after each package chain.

`Package-Configure` persists the own usage, `DEPENDS` and `LINKDEPENDS` of the complete
package graph, including empty lists and without flattening them, and sets and persists this package's
`FOUND` as `yes`. Dependencies need not have their own Pt-specific probe,
for example bzip2 and Brotli from a FreeType bundle. The found flag is not
one of the usage variables, and setting it does not select the provider.

## Modules {#modules}

Three modules own the mechanism:

- `package.jam` defines the common variable interface, its accessors,
        `Package-Dependencies`, `Package-LinkDependencies`, `Package-Status` and
    `Package-Configure`. It knows nothing about
  prebuilt bundles, source package roots, configure options, or
  resolution order.
- `prebuilt.jam` maps a prebuilt bundle onto the common variables.
- `builtin.jam` selects source packages from a root directory.

`package.jam` is included from Jambase. `prebuilt.jam` is loaded on
demand by `Jamconfigure`. `builtin.jam` is loaded by `Jamconfigure`
and by the parent `Jamfile`.

## Configure {#configure}

Resolution order and Configure dispatch live in `Jamconfigure`. It is
the only place that knows about user settings, configure options,
prebuilt and builtin.

For each package the steps are independent `if`s. Each step runs only
while `WITH_pkg` is still empty. The first success sets `WITH_pkg` to
the package name the winning rule returns. Empty means not found.
`WITH_pkg` is a configure selection. It is not persisted and it is not
how a consumer detects the package.

1. Builtin override: `--with-inline-xxx` is given and
   `Builtin-Configure pkg : dir` succeeds. This overrides every other
   source.
2. Prebuilt or system/custom: when `--with-prebuilt` is selected,
   `Jamconfigure` calls `Prebuilt-Import root` once after fetch.
   `Prebuilt-Enable` runs only when `WITH_PREBUILT` is set. It fills
   still-empty flag variables when the bundle contains the package
   (side effect only). Already set values (including `-s` overrides)
   are left unchanged. Then the package-specific `*-Configure pkg`
   reads the current package state (prebuilt paths, `-s` hints, or
   empty for a system probe). Custom `-s` settings are hints for the
   system probe. They sit in `pkg.*` before any rule runs.
3. Builtin fallback: `Builtin-Configure pkg : dir` succeeds when
   nothing earlier did.

`Prebuilt-Enable` returns the package name when the bundle contains it,
empty otherwise. Its return value is not assigned to `WITH_pkg`. It
fills still-empty flag variables and publishes the bundle's `LINKDEPENDS`.

`Builtin-Configure pkg : dir` joins `dir` to the source root, sets
`pkg.TOP`, and includes the source package's `Jamconfigure`. That file
publishes its own usage and both dependency lists only after its checks succeed. A non-empty
`pkg.TARGET` is the success signal. On success the rule persists
`pkg.TOP`, the six usage variables and both dependency lists via `Package-Configure` and
returns the package name. A missing directory returns empty. A missing
package `Jamconfigure` is an `Exit`. A configure error in the package
`Jamconfigure` calls `Exit` and aborts. The rule does not set
`pkg.TARGET`.

A library `*-Configure` rule takes the package name. It reads the current flag
values from the accessors as hints. It does not know whether they came
from a prebuilt bundle, a user override, or an empty system probe.

Declared `DEPENDS` also count as hints. pkg-config is queried only when
the five own flag variables and `DEPENDS` are all empty. With any hints,
the rule uses direct compiler/linker probes. The pkg-config path consumes
only pkg-config's own output, without adding manual dependency requirements.

Before that choice, the rule reads only its own usage and `Package-Depends`.
It expands the dependency graph only in the direct probe path. pkg-config
output and guessed include directories are local candidates, adopted only
after a successful probe. Rejected pkg-config candidates cannot affect
direct fallback probes, and failed candidates never change stored properties.

It probes with `CheckBuildC++`. `FIncludes` of `INCLUDES` and `FLibPath`
of `LIBDIR` appear only on the probe line, together with `LINKLIBS` and
`LINKFLAGS`. On success it writes the five flag variables unmerged
through the `Package-Set*` accessors (`LIBDIR` still raw, `LINKFLAGS`
still extra flags), persists them with `Package-Configure`, and returns
the package name. On failure it returns empty and leaves the variables
unchanged. It does not set `pkg.TARGET`.

`pkg.TARGET` is set only by a builtin package `Jamconfigure`. Consumers
detect a source package by a non-empty target. `WITH_BUILTIN_xxx` holds
the inline option during configure. It is not persisted and it is not
how a consumer detects a builtin package.

`Package-Configure` persists each package's own usage, `DEPENDS` and `LINKDEPENDS`.
`*-Configure` and `Builtin-Configure` call it on success. That call
also sets `pkg.FOUND` to `yes`. An unfound package does not call it,
so `pkg.FOUND` stays empty and no values are persisted for later build
steps.

When builtin is selected the package-specific `*-Configure` is not
called. The source package `Jamconfigure` has already published the
six usage variables and both dependency lists.

### System features {#system-features}

System features are not packages. A package describes a library or
module; a feature describes a capability of the target environment.
The rules in `jam/lib/posix.jam` and `jam/lib/win32.jam` probe the
configured compiler, SDK and sysroot without the Package interface.

A feature uses `Posix-<Feature>-Configure` or
`Win32-<Feature>-Configure`. On success it returns `yes`; otherwise it
returns an empty list. The return value equals the stored availability
and supports boolean fallback chains in `Jamconfigure`.

Each call explicitly sets and persists `<family>.<feature>.AVAIL`
as `yes` on success or an empty list on failure. For example,
`Posix-Getentropy-Configure` stores `posix.getentropy.AVAIL`.
The corresponding `*-Available` accessor likewise returns `yes` or an
empty list. Both forms can be used directly in a Jam condition.

Link-backed features also provide `LINKLIBS` and `LINKFLAGS`, with
`*-LinkLibs` and `*-LinkFlags` accessors. Their Configure rules own
library and linker-option detection. Existing values are tested as
hints before standard alternatives. `LINKLIBS` changes only after a
successful test, including being cleared when no additional libraries
are needed. `LINKFLAGS` is preserved throughout the tests. Failure
preserves both input lists. All three result variables are persisted
with `Configure`. Only `AVAIL` determines whether the link settings
were verified. Empty link requirements can be a successful result.
The link accessors return an empty list for unavailable features, not
the retained input hints. No unrelated Package fields are required.
Consumers preserve link argument order;
the feature interface does not deduplicate arbitrary linker tokens.

Header and function capabilities are separate. Call
`Posix-SysRandom-Configure` before `Posix-Getentropy-Configure`.
The first tests inclusion of `sys/random.h` and stores
`posix.sysrandom.AVAIL`. The second performs a link test with `unistd.h`
and the detected optional header. `Posix-Getrandom-Configure` separately
link-tests `getrandom` from `sys/random.h`. Header availability does not
imply function availability. These features need only `AVAIL`, not
header-name metadata or synthetic link fields.

The parent project owns required-feature errors, alternative selection,
and implementation defines. It tries Getentropy then Getrandom using a
local `WITH_RANDOM`. When neither succeeds, Pt's existing runtime
implementation uses `/dev/urandom`; there is no Urandom detection rule.
POSIX and Mach clocks are likewise independent features; the project
selects the fallback and generates `WITH_MACH_CLOCK`. None of the generic
rules emits Pt implementation defines. Feature Configure rules report
their results directly with `EchoOption`, not `Package-Status`.

`Win32-Api-Configure` and `Posix-Api-Configure` are special API-family
probes which set, report and persist `TARGET_OSAPI` on success. The Pt
configuration retains an existing selection. With none, it tries Win32
then POSIX and rejects a target for which neither probe succeeds.

## Reporting {#reporting}

`Jamconfigure` calls `Package-Status` after the chain. That is the whole
package report. `Package-Status` prints the found line first, then the
six usage variables, `DEPENDS` and `LINKDEPENDS`.

The found value is `yes` when `Package-Configure` ran, and `no` when it
did not. Every bracket names the variable behind its line. For library
packages the usage brackets identify the supported `-s` hints.
`pkg.FOUND` is reporting only. Setting it does not select the package.

A set `pkg.TARGET` is a builtin package. A set `pkg.LIBDIR` with an
empty `pkg.TARGET` is a prebuilt package. A system find has neither.

A failed stage is silent. Probe attempts (`ZLib-Probe`,
`PkgConfig-Exists`, individual link-name guesses) print nothing. Their
detail is already in `ConfigureLog`. `*-Configure` and
`Builtin-Configure` do not print and do not call `Package-Status`.
`Prebuilt-Enable` prints nothing. It fills hints.

`Jamconfigure` prints no found line of its own. The selection lines stay.
Those are `--with-inline-*`, and for SSL `WITH_SSL` and `PT_SSL_IMPL`.

```
Package-Status zlib ;
```

```
- zlib found [zlib.FOUND]: yes
- zlib includes [zlib.INCLUDES]: <pkg.INCLUDES>
- zlib defines [zlib.DEFINES]: <pkg.DEFINES>
- zlib libs [zlib.LINKLIBS]: <pkg.LINKLIBS>
- zlib library dir [zlib.LIBDIR]: <pkg.LIBDIR>
- zlib link flags [zlib.LINKFLAGS]: <pkg.LINKFLAGS>
- zlib target [zlib.TARGET]: <pkg.TARGET>
- zlib dependencies [zlib.DEPENDS]: <pkg.DEPENDS>
- zlib link dependencies [zlib.LINKDEPENDS]: <pkg.LINKDEPENDS>
```

When nothing was found, `pkg.FOUND` prints `no` and the six variables
are empty. The same reporting applies to png, jpeg and FreeType. For
SSL, `Package-Status` follows for the selected backend and prints that
package's found flag. `nossl` has no package to print.

### zlib example

```
Load zlib.jam ;

WITH_BUILTIN_ZLIB = [ HasOption --with-inline-zlib ] ;
EchoOption --with-inline-zlib : "Using inline zlib" : $(WITH_BUILTIN_ZLIB:E=no) ;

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
```

The same pattern applies to png, jpeg and FreeType. `--with-inline-xxx`
skips prebuilt and system. `Builtin-Configure` runs once as override or
as fallback.

### SSL backends

`Jamconfigure` selects the Pt-Ssl backend from packages `openssl` and
`mbedtls`. Builtin only with `--with-inline-openssl` or
`--with-inline-mbedtls`. `--with-openssl` and `--with-mbedtls` name the
prebuilt or system backend.

Independent `if`s, each `if ! $(WITH_SSL)`. Explicit flags run first:

1. `--with-inline-openssl`: `Builtin-Configure openssl : dir`
2. `--with-openssl`: `Prebuilt-Enable openssl` and `OpenSsl-Configure openssl`
3. `--with-inline-mbedtls`: `Builtin-Configure mbedtls : dir`
4. `--with-mbedtls`: `Prebuilt-Enable mbedtls` and `MbedTls-Configure mbedtls`
5. Default openssl: `Prebuilt-Enable openssl` and `OpenSsl-Configure openssl`
6. Default mbedtls: `Prebuilt-Enable mbedtls` and `MbedTls-Configure mbedtls`
7. `PT_SSL_IMPL = nossl`

Success sets `WITH_SSL` and `PT_SSL_IMPL` to `openssl` or `mbedtls`.
`Pt-Ssl` reads the accessors of that package. The bcrypt probe for
builtin mbedtls lives in `src/mbedtls/Jamconfigure`.
