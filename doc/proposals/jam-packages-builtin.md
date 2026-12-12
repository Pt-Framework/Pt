---
proposal: jam-packages.md
---

# Builtin Source Packages

A source package lives in a directory the parent names at configure.
It may be a plain directory or a git submodule. It is never fetched at
configure time. When selected it is built as part of the project and
exposes itself through the common package variables.

The package name is the public identity. Parent and package files use
the same name for `Builtin-Configure`, `Package-Status`, `Package-Configure`,
`Builtin-SubInclude`, `Builtin-Set`, `Builtin-Get`, and the six
usage variables. There is no renaming.

A builtin package is also a consumer of the package interface. It may
depend on other packages. Those dependencies are already resolved when
the builtin is configured. The builtin does not care whether a
dependency is itself builtin, prebuilt, or system. As a provider it
publishes only its own usage on the six variables and names direct
dependencies in `pkg.DEPENDS`. It publishes the subset that link consumers
must additionally link in `pkg.LINKDEPENDS`. Its own build uses the complete
graph; downstream Jamfiles use the exported graph for compilation and linking.

## Timing {#timing}

Package resolution in `Jamconfigure` finishes before any
`Builtin-SubInclude` runs. Dependencies are resolved before the
packages that need them. For the current set the order is zlib, then
png, jpeg, FreeType, then openssl.

When `Builtin-Configure` includes a package `Jamconfigure`, and later when
the package `Jamfile` is entered, the six variables of every dependency
are already final. The `Jamconfigure` references dependency package names
without copying their usage. The `Jamfile` calls `Package-Dependencies`
and reads the resulting package list through the usage accessors to compile.

## Init {#init}

`builtin.jam` is loaded by `Jamconfigure` and by the parent `Jamfile`.
Jambase does not load it. It provides:

```
Builtin-Top pkg
Builtin-Configure pkg : dir +
Builtin-SubInclude pkg
Builtin-Set pkg : var : value
Builtin-Get pkg : var
```

`Builtin-Configure` joins `dir` with `FDirName` to form the source
root and returns the package name when the package succeeds, empty
otherwise.

Presence is a directory check. There is no network access and no
download. When the root exists the rule clears previous common package
hints, including `LINKDEPENDS`, sets `pkg.TOP`, and includes the package's `Jamconfigure`. When
`pkg.TARGET` is set it persists
`pkg.TOP`, the six usage variables and both dependency lists via `Package-Configure` and
returns the package name. It does not print. It does not set
`pkg.TARGET`.

- If the directory is missing the rule returns empty.
- If the package `Jamconfigure` is missing the rule calls `Exit`.
- If the package `Jamconfigure` calls `Exit` the whole configure aborts.
- If the package sets `pkg.TARGET` the rule returns the package name.

The parent names the source path once, at configure:

```
WITH_PNG = [ Builtin-Configure png : $(PT_TOP) src libpng ] ;
```

## Target {#target}

The source package sets the common variables itself in its own
`Jamconfigure`, after `Builtin-Configure` has set `pkg.TOP`:

```
Package-SetIncludes png : [ Builtin-Top png ] ;
Package-SetTarget   png : png ;
Package-SetDepends  png : zlib ;
Package-SetLinkDepends png : zlib ;
```

(`z` or `libz`, whichever name the `Library` or `SharedLibrary` rule
uses.) `Package-SetTarget` sets this package's library name.

A non-empty `pkg.TARGET` is how `Builtin-Configure` and consumers detect a
builtin package. There is no separate status flag. `WITH_BUILTIN_xxx`
holds the inline option during configure. It is not persisted and it
is not how a consumer detects a builtin package.

The package `Jamconfigure` uses `Builtin-Top` for its source root. It
does not mention the parent tree (`PT_TOP`) or the relative tokens the
parent passed to `Builtin-Configure`.

## Descent {#descent}

The parent Jamfile includes a selected builtin with `Builtin-SubInclude`
only when `Package-Target` is set. The rule is not a no-op for an
unselected package.

`Builtin-SubInclude` sets the `SubDir` Jamrules gate `pkg.TOP-included`
and then `SubInclude pkg.TOP`. The package Jamfile calls `SubDir pkg.TOP`.
The gate stops `SubDir` from loading `$(pkg.TOP)/Jamrules`.

```
if [ Package-Target png ]
{
    Builtin-Set png : OUTPUT_TARGET : $(PT_OUTPUT_TARGET) ;
    Builtin-Set png : OUTPUT_OBJECT : $(PT_OUTPUT_OBJECT) ;
    Builtin-SubInclude png ;
}
```

The package Jamfile:

```
SubDir png.TOP ;
```

## Output properties {#output}

Locate is parent to builtin. The parent sets package-specific names
the Jamfile reads. The caller knows the names from that Jamfile. There
is no advertised need-list.

```
Builtin-Set pkg : var : value
Builtin-Get pkg : var
```

The values live as `pkg.var` (for example `png.OUTPUT_TARGET`). Names
are specific to the package. libpng uses `OUTPUT_TARGET` and
`OUTPUT_OBJECT`. Another package may use other names.

The package applies the real Jam rules when the property is set.
Unset means locate from `SubDir pkg.TOP`.

```
if [ Builtin-Get png : OUTPUT_OBJECT ]
{
    SubDirObjects [ Builtin-Get png : OUTPUT_OBJECT ] png ;
}

Library png : png.c ... ;

if [ Builtin-Get png : OUTPUT_TARGET ]
{
    MakeLocate png : [ Builtin-Get png : OUTPUT_TARGET ] ;
}
```

The parent sets the properties in the Jamfile before `Builtin-SubInclude`,
only when `Package-Target` is set. They are not persisted.

## Dependencies {#dependencies}

The source package `Jamconfigure` publishes only its own usage and
direct `DEPENDS` and `LINKDEPENDS` names. It does not copy dependency flags or append
dependency targets. `Package-Target png` therefore always returns only
PNG's target, independent of zlib's provider.

The package `Jamfile` expands its package graph and consumes the resulting
usage to compile. A static `Library` does not link. Final consumers collect
all required library targets and external libraries through
`Package-LinkDependencies`. A static provider exports the dependencies
needed to resolve its objects. A shared provider exports only dependencies
its consumers must additionally link. Its private dependencies stay in
`DEPENDS`; an empty `LINKDEPENDS` does not forward them. A non-empty `TARGET`
identifies a source-built provider, not whether its library is static or shared.

Example for png that depends on zlib:

```
# src/libpng/Jamconfigure
Package-SetIncludes png : [ Builtin-Top png ] ;
Package-SetTarget   png : png ;
Package-SetDepends  png : zlib ;
Package-SetLinkDepends png : zlib ;

# src/libpng/Jamfile
SubDir png.TOP ;

local packages = [ Package-Dependencies png ] ;
SubDirHdrs [ Package-Includes $(packages) ] ;
SubDirCcFlags [ Package-Defines $(packages) ] ;

if [ Builtin-Get png : OUTPUT_OBJECT ]
{
    SubDirObjects [ Builtin-Get png : OUTPUT_OBJECT ] png ;
}

Library png : png.c ... ;

if [ Builtin-Get png : OUTPUT_TARGET ]
{
    MakeLocate png : [ Builtin-Get png : OUTPUT_TARGET ] ;
}
```

The png sources are C, so the Jamfile uses `SubDirCcFlags`. A C++
consumer uses `SubDirC++Flags`.

The consumer of png resolves one exported package list for compilation and
linking:

```
local deps = [ Package-LinkDependencies png ] ;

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
    LinkLibraries tgt : [ Package-Target $(deps) ] ;
}

LinkLibs  tgt : [ Package-LinkLibs $(deps) ] ;
LinkFlags tgt : [ FLibPath [ Package-LibDir $(deps) ] ]
                [ Package-LinkFlags $(deps) ] ;
```

Builtin, prebuilt and custom packages use the same explicit expansion.
For `png jpeg freetype`, zlib is collected once when an exported path requires
it, after all packages that consume it. Private dependencies of shared
providers do not add link arguments; a remaining static path still does.
Raw flags within a package remain unchanged.

## Selection {#selection}

Builtin is used in two cases only:

- Override: `--with-inline-xxx` is given and `Builtin-Configure` returns the
  package name. This overrides prebuilt and system/custom.
- Fallback: nothing earlier (prebuilt or system/custom) succeeded and
  `Builtin-Configure` returns the package name.

Presence of the root alone does not select the package. Without the
option and without a failed earlier step the package is not builtin.

When builtin is selected the package-specific `*-Configure` is not
called. The source package has already published the six usage variables
and both dependency lists.

The parent stores the inline option and skips prebuilt and system
while it is set. `Builtin-Configure` then runs once, as override or as
fallback:

```
WITH_BUILTIN_PNG = [ HasOption --with-inline-libpng ] ;
EchoOption --with-inline-libpng : "Using inline libpng" : $(WITH_BUILTIN_PNG) ;

if ! $(WITH_BUILTIN_PNG)
{
    if $(WITH_PREBUILT)
    {
        Prebuilt-Enable png ;
    }

    WITH_PNG = [ Png-Configure png ] ;
}

if ! $(WITH_PNG)
{
    WITH_PNG = [ Builtin-Configure png : $(PT_TOP) src libpng ] ;
}
```
