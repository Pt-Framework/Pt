\page jam-packages-page Jam Packages

A Jam project can consume third-party libraries from three kinds of providers:
@ref jam-builtin-page "builtin source packages" built as part of the project,
@ref jam-prebuilt-page "prebuilt dependency bundles", or libraries installed
on the system and supplied through pkg-config, @c --include, or @c -s hints.
The base layer in @c package.jam exposes all of them through one uniform
package and component model so consumer @c Jamfile scripts do not need to know
how a dependency was provided.

This page covers:

- @ref jam-packages-page-Model
- @ref jam-packages-page-Consuming
- @ref jam-packages-page-Configure
- @ref jam-packages-page-Features
- @ref jam-packages-page-API

@section jam-packages-page-Model The Package and Component Model

The package interface follows the Common Package Specification (CPS)
component model. A @b package is the top-level dependency unit discovered and
persisted during configure (for example @c zlib, @c libpng, or @c openssl).
Each package declares one or more @b components that carry the concrete
artifacts, compiler requirements, and link requirements.

Packages and components are stored in dotted Jam variables. Component names
are qualified with their package name as @c <pkg>.<name>. A component whose
name equals its package name uses just @c <pkg> without repeating the prefix:
for example @c openssl declares components @c ssl and @c crypto (giving
@c openssl.ssl and @c openssl.crypto), whereas @c zlib declares the single
component @c zlib (addressed simply as @c zlib).

Package-level variables describe metadata and package-to-package dependencies:

@verbatim
<pkg>.VERSION     # package version (empty if unknown)
<pkg>.COMPONENTS  # component names without package prefix
<pkg>.DEPENDS     # direct dependency package names
<pkg>.FOUND       # "yes" after Package-Configure succeeds, empty otherwise
@endverbatim

Component-level variables describe one library, interface, or runtime artifact:

@verbatim
<component>.TYPE           # archive | dylib | interface | module | executable
<component>.LOCATION       # primary artifact path (runtime DLL/SO or static archive)
<component>.LINK_LOCATION  # separate link artifact path (Windows import library)
<component>.INCLUDES       # raw include directories
<component>.DEFINITIONS    # raw preprocessor tokens (formatted with FDefines by callers)
<component>.COMPILE_FLAGS  # additional native C/C++ compiler flags
<component>.REQUIRES       # direct public compile/link component dependencies
<component>.DYLD_REQUIRES  # direct private runtime-only component dependencies
<component>.LINK_LIBRARIES # additional external library paths
<component>.LINK_FLAGS     # native linker arguments (for example system libraries)
<component>.LINK_LANGUAGES # link language metadata (when applicable)
<component>.TARGET         # Jam library target name for source-built components
@endverbatim

Several invariants keep the model uniform across all providers:

- <b>Raw vs. formatted values.</b> @c INCLUDES holds raw directories and
  @c DEFINITIONS holds raw preprocessor tokens such as @c FOO=1. Consumers
  apply @c FDefines when passing definitions to @c SubDirCcFlags or
  @c SubDirC++Flags. @c COMPILE_FLAGS and @c LINK_FLAGS hold native flags and
  are preserved in order without deduplication or reordering.
- <b>Source vs. external artifacts.</b> A non-empty @c TARGET binds a component
  to a Jam library target created by @c Library (@c TYPE = @c archive) or
  @c SharedLibrary (@c TYPE = @c dylib). Prebuilt and system components leave
  @c TARGET empty and supply concrete artifact paths in @c LOCATION /
  @c LINK_LOCATION or linker flags in @c LINK_FLAGS.
- <b>Multi-library packages.</b> A package that provides several libraries can
  expose each library as its own artifact component (for example
  @c openssl.ssl and @c openssl.crypto) or group them behind an @c interface
  component whose @c REQUIRES lists the underlying components.
- <b>Public vs. runtime requirements.</b> @c REQUIRES lists components whose
  headers, definitions, and link arguments every consumer must inherit. A
  static library (@c archive) puts its dependencies in @c REQUIRES because
  final consumers must link them to resolve symbols. A shared library
  (@c dylib) puts dependencies needed only by the dynamic loader into
  @c DYLD_REQUIRES so consumers deploy those runtime libraries without
  inheriting their compile or link flags.

@section jam-packages-page-Consuming Consuming Packages in Jamfiles

Load @c package.jam in the top-level @c Jamfile before descending into modules
that consume packages. A module @c Jamfile never copies or flattens dependency
flags by hand. Instead, it expands the transitive public requirement graph
with @c Package-Requirements-Of and feeds the resulting component list to the
ordinary Jam build rules:

@code
local deps = [ Package-Requirements-Of libpng libjpeg freetype ] ;

SubDirHdrs [ Package-Includes-Of $(deps) ] ;
SubDirC++Flags [ FDefines [ Package-Defines-Of $(deps) ] ]
               [ Package-CFlags-Of $(deps) ] ;

SharedLibrary MyLib : ... ;

LinkLibraries MyLib : [ Package-Libraries-Of $(deps) ] ;
LinkSharedLibraries MyLib : [ Package-SharedLibraries-Of $(deps) ] ;
LinkLibs MyLib : [ Package-LinkArguments-Of $(deps) ] ;
@endcode

C targets pass definitions and compile flags to @c SubDirCcFlags instead of
@c SubDirC++Flags.

@c Package-Requirements-Of resolves @c REQUIRES transitively and orders every
consumer before the components it depends on, returning each component once.
For example, if @c libpng and @c freetype are static libraries that both
require @c zlib, @c zlib appears once after both of them. Unknown components
and circular @c REQUIRES graphs abort with @c Exit.

The usage getters (@c Package-Includes-Of, @c Package-Defines-Of,
@c Package-CFlags-Of, @c Package-Libraries-Of, @c Package-SharedLibraries-Of,
and @c Package-LinkArguments-Of) read only the components in the list passed
to them without walking dependencies again:

- @c Package-Libraries-Of returns @c TARGET names of source-built @c archive
  components for @c LinkLibraries.
- @c Package-SharedLibraries-Of returns @c TARGET names of source-built
  @c dylib components for @c LinkSharedLibraries.
- @c Package-LinkArguments-Of collects external link artifacts
  (@c LINK_LOCATION if set, otherwise @c LOCATION for non-source,
  non-interface components), @c LINK_LIBRARIES, and @c LINK_FLAGS in component
  order. Pass its result to @c LinkLibs so it is placed after object files on
  the link line.

To collect runtime files such as DLLs or shared objects for staging and
installation, expand both @c REQUIRES and @c DYLD_REQUIRES with
@c Package-RuntimeRequirements-Of and query @c Package-RuntimeFiles-Of. See
@ref jam-prebuilt-page-Deploy for the complete deployment pattern.

@section jam-packages-page-Configure Provider Resolution, Probes, and Reporting

Three independent Jam modules own the configure mechanism:

- @c package.jam defines the common variable model, graph resolution,
  persistence (@c Package-Configure), and reporting (@c Package-Status). It
  knows nothing about prebuilt bundles, builtin directories, or configure
  options.
- @c prebuilt.jam maps a prebuilt bundle onto the common package and component
  variables (see @ref jam-prebuilt-page).
- @c builtin.jam configures and includes source packages from project
  subdirectories (see @ref jam-builtin-page).

The project @c Jamconfigure loads these modules and owns the resolution order
and command-line options.

@subsection jam-packages-page-Resolution Resolution Order

For packages that support builtin, prebuilt, and system providers (such as
@c zlib, @c libpng, @c libjpeg, and @c freetype), @c Jamconfigure resolves one
provider per package using independent @c if stages:

@code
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
    WITH_ZLIB = [ Builtin-Configure zlib : TOP src zlib ] ;
}

Package-Status zlib ;
@endcode

1. <b>Builtin override.</b> When @c --with-inline-<pkg> is passed, prebuilt and
   system discovery are skipped and @c Builtin-Configure runs directly.
2. <b>Prebuilt, explicit hints, or system probe.</b> Otherwise, if
   @c --with-prebuilt is active, @c Prebuilt-Enable fills only still-empty
   variables from the bundle so user overrides from @c -s, @c Jamlocal, or
   @c --include keep precedence. The library's @c *-Configure rule then probes
   and validates the candidate.
3. <b>Builtin fallback.</b> If the probe fails, @c Builtin-Configure tries the
   project's source tree as a fallback.

Packages must be configured in dependency order (for example @c zlib before
@c libpng and @c freetype) so that every dependency's variables are already
final when a dependent package probes or configures.

@subsection jam-packages-page-Probes Library Configure Probes

Each external library module (for example @c zlib.jam, @c libpng.jam,
@c libjpeg.jam, @c freetype.jam, @c openssl.jam, @c mbedtls.jam) provides a
@c *-Configure rule that takes the package name. The probe rule does not know
whether hints came from a prebuilt bundle, @c --include, or @c -s overrides:

- <b>pkg-config path.</b> @c pkg-config is queried only when no components are
  declared yet and all explicit component hints (@c INCLUDES, @c DEFINITIONS,
  @c COMPILE_FLAGS, @c LINK_LIBRARIES, @c LINK_FLAGS, @c REQUIRES) are empty.
  pkg-config output is verified with @c CheckBuildC++ before adoption.
- <b>Declared components path.</b> When @c Package-Components is already
  non-empty (for example filled by @c Prebuilt-Enable or @c --include), the
  probe expands @c Package-Requirements-Of and verifies the declared
  components with @c CheckBuildC++ without falling back to library name
  guesses.
- <b>Hint and default library path.</b> When no components are declared yet,
  the probe tests supplied hints against standard library names for the
  package and, on success, publishes an @c interface component containing the
  verified usage.
- <b>Persistence and failure handling.</b> On success the rule calls
  @c Package-Configure and returns the package name. On failure it returns
  empty and leaves all stored package and component properties unchanged.
  Probe attempts write diagnostics only to @c ConfigureLog and print nothing
  to standard output.

@subsection jam-packages-page-Reporting Persistence and Status Reporting

@c Package-Configure sets @c <pkg>.FOUND to @c yes and persists the package
and component variables of the complete @c Package-Dependencies graph into
@c Jamrules (including empty lists, without flattening component
requirements). Dependencies such as transitive prebuilt libraries therefore
do not need their own probe call to be persisted.

After the resolution chain completes, @c Jamconfigure calls
@c Package-Status:

@code
Package-Status freetype : FreeType ;
@endcode

@c Package-Status prints @c <pkg>.FOUND (@c yes if @c Package-Configure ran,
otherwise @c no), package metadata (@c VERSION, @c COMPONENTS, @c DEPENDS),
and every property of each declared component via @c EchoOption. Every bracket
shows the exact variable name that can also be supplied via @c -s.
@c <pkg>.FOUND is persisted availability state only; setting it by hand does
not configure or select a provider.

@section jam-packages-page-Features System Features vs. Packages

Platform capabilities probed by @c posix.jam and @c win32.jam are not
packages. A package represents a library or module; a system feature
represents a capability of the configured compiler, SDK, or target OS API
(such as @c pthread, @c dl, @c clock, @c getentropy, @c wsa, @c psapi, or
@c bcrypt).

System features follow a smaller, dedicated convention without @c package.jam:

- Configure rules are named @c Posix-<Feature>-Configure or
  @c Win32-<Feature>-Configure. They return @c yes on success or an empty list
  on failure, supporting fallback chains in @c Jamconfigure.
- Availability is stored and persisted in @c <family>.<feature>.AVAIL (for
  example @c posix.getentropy.AVAIL or @c win32.bcrypt.AVAIL) and queried with
  the matching @c *-Available accessor.
- Link-backed features also provide @c LINKLIBS and @c LINKFLAGS with
  @c *-LinkLibs and @c *-LinkFlags accessors. Existing values are tested as
  hints before standard alternatives; failure preserves the input hints while
  the accessors return empty for unavailable features. An empty link list can
  be a valid successful result when no extra library is required.
- Header and function probes remain separate (for example
  @c Posix-SysRandom-Configure before @c Posix-Getentropy-Configure).
- @c Win32-Api-Configure and @c Posix-Api-Configure probe the target OS API
  family and set, report, and persist @c TARGET_OSAPI on success.
- Feature configure rules report their own results via @c EchoOption rather
  than @c Package-Status, and leave fallback choices and project-specific
  preprocessor defines to the parent @c Jamconfigure.

@section jam-packages-page-API Jam Rules

Package-level rules in @c package.jam:

- @c Package-Avail ( pkg ) \n
  Returns @c yes when @c pkg was configured with @c Package-Configure,
  otherwise empty.
- @c Package-Version ( pkg ) \n
  Returns @c <pkg>.VERSION.
- @c Package-Components ( packages * ) \n
  Returns qualified component names (@c pkg.name, or @c pkg when @c name equals
  @c pkg) declared in @c COMPONENTS.
- @c Package-SetComponents ( pkg : names * ) \n
  Replaces @c <pkg>.COMPONENTS with unqualified component names.
- @c Package-Targets ( packages * ) \n
  Returns all source-built Jam library targets declared by the components of
  @c packages.
- @c Package-Depends ( packages * ) \n
  Returns direct @c DEPENDS package names without graph traversal.
- @c Package-SetDepends ( pkg : packages * ) \n
  Replaces @c <pkg>.DEPENDS with direct dependency package names.
- @c Package-Dependencies ( packages * ) \n
  Returns @c packages and their transitive @c DEPENDS packages once. Aborts
  with @c Exit on unknown packages.
- @c Package-Status ( pkg : name ? ) \n
  Prints @c FOUND, package metadata, and every component property via
  @c EchoOption. Uses optional @c name as the display label for the found
  line.
- @c Package-Configure ( pkg ) \n
  Sets @c <pkg>.FOUND to @c yes and persists all package and component
  properties across <code>[ Package-Dependencies $(pkg) ]</code>.

Component-level accessors and mutators (these operate only on the listed
components without traversing requirements):

- @c Package-Type-Of ( components * ) / @c Package-SetType-Of ( component : value ) \n
  Reads or sets @c TYPE (@c archive, @c dylib, @c interface, @c module, or
  @c executable).
- @c Package-Files-Of ( components * ) \n
  Returns @c LOCATION paths of the named components.
- @c Package-LinkFiles-Of ( components * ) \n
  Returns @c LINK_LOCATION paths of the named components.
- @c Package-Includes-Of ( components * ) / @c Package-SetIncludes-Of ( component : values * ) \n
  Reads or sets raw include directories (@c INCLUDES).
- @c Package-Defines-Of ( components * ) / @c Package-SetDefines-Of ( component : values * ) \n
  Reads or sets raw preprocessor tokens (@c DEFINITIONS).
- @c Package-CFlags-Of ( components * ) / @c Package-SetCFlags-Of ( component : values * ) \n
  Reads or sets native compiler flags (@c COMPILE_FLAGS).
- @c Package-LinkLibs-Of ( components * ) / @c Package-SetLinkLibs-Of ( component : values * ) \n
  Reads or sets additional external library paths (@c LINK_LIBRARIES).
- @c Package-LinkFlags-Of ( components * ) / @c Package-SetLinkFlags-Of ( component : values * ) \n
  Reads or sets native linker arguments (@c LINK_FLAGS).
- @c Package-Targets-Of ( components * : type ? ) / @c Package-SetTarget-Of ( component : target ) \n
  Reads source-built @c TARGET names (optionally filtered by @c type) or binds
  a component to a Jam library target.
- @c Package-Libraries-Of ( components * ) \n
  Returns source-built @c archive targets for @c LinkLibraries.
- @c Package-SharedLibraries-Of ( components * ) \n
  Returns source-built @c dylib targets for @c LinkSharedLibraries.
- @c Package-Requires-Of ( components * ) / @c Package-SetRequires-Of ( component : values * ) \n
  Reads or sets direct public compile/link component requirements
  (@c REQUIRES).
- @c Package-DyldRequires-Of ( components * ) / @c Package-SetDyldRequires-Of ( component : values * ) \n
  Reads or sets direct private runtime component requirements
  (@c DYLD_REQUIRES).

Graph resolution and consumption rules:

- @c Package-Requirements-Of ( components * ) \n
  Returns @c components and all transitive @c REQUIRES dependencies once,
  ordered with every consumer before its dependencies. Aborts on unknown
  components or cycles.
- @c Package-RuntimeRequirements-Of ( components * ) \n
  Returns @c components and all transitive @c REQUIRES and @c DYLD_REQUIRES
  dependencies once. Aborts on unknown components; runtime cycles are allowed.
- @c Package-LinkArguments-Of ( components * ) \n
  Returns quoted external link artifact paths (@c LINK_LOCATION or
  @c LOCATION), @c LINK_LIBRARIES, and @c LINK_FLAGS in component order for
  @c LinkLibs. Rejects non-linkable component types.
- @c Package-RuntimeFiles-Of ( components * ) \n
  Returns unique @c LOCATION files of @c dylib, @c module, and @c executable
  components for runtime deployment.
