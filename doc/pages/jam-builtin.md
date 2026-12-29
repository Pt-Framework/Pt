\page jam-builtin-page Builtin Packages

A Jam project can build third-party libraries from source trees inside the
repository instead of taking them from the system or from
@ref jam-prebuilt-page "prebuilt dependency bundles". The @c builtin.jam
module provides this provider layer on top of the common package and
component interface in @ref jam-packages-page "package.jam".

Builtin packages are never fetched over the network at configure time. When
selected, a builtin package publishes its components through @c package.jam
so consumer @c Jamfile scripts cannot tell whether a dependency was built
from sources, loaded from a prebuilt bundle, or found on the system.

This page covers:

- @ref jam-builtin-page-Layout
- @ref jam-builtin-page-Configure
- @ref jam-builtin-page-Descent
- @ref jam-builtin-page-Deps
- @ref jam-builtin-page-Selection
- @ref jam-builtin-page-API

@section jam-builtin-page-Layout Wrapper Directory Layout

A builtin package directory is owned by the parent repository and holds the
Jam integration files (@c Jamconfigure, @c Jamfile, and any optional static
configuration headers). An unmodified upstream source tree, such as a git
submodule or an unpacked release archive, lives in a subdirectory underneath
that wrapper directory:

@verbatim
src/<pkg>/
  Jamconfigure
  Jamfile
  content/        # unmodified upstream source tree or git submodule
@endverbatim

- @c builtin.jam does not prescribe a name for the upstream subdirectory. Each
  package's @c Jamconfigure and @c Jamfile own its internal layout (for
  example @c content/ as in @c src/zlib, @c include/ and @c library/ as in
  @c src/mbedtls, or files directly in the package directory for a Jam-native
  package).
- There is no separate @c <pkg>.SOURCE variable. The parent names only the
  package directory once in @c Builtin-Configure.
- The package name is the public identity across the parent @c Jamconfigure,
  the parent @c Jamfile, and the package's own @c Jamconfigure and
  @c Jamfile. There is no renaming.
- Submodule checkout state is not used to make packages optional. A wrapper's
  @c Jamconfigure does not probe whether its upstream subdirectory is
  populated; optionality is controlled by configure options in the parent. If
  a required submodule has not been checked out yet, the user can fetch it and
  build without re-running configure.
- Standalone builds invoked directly inside a builtin package directory and
  external source roots outside a parent root variable are deliberate
  non-goals.

@section jam-builtin-page-Configure Configuring a Builtin Package

Load @c builtin.jam in both @c Jamconfigure and the parent @c Jamfile
(@c Jambase does not load it; @c builtin.jam loads @c package.jam itself).
The parent invokes @c Builtin-Configure with the package name and standard
@c SubDir tokens (a parent root variable name followed by subdirectory
tokens, matching @c SubDir and @c SubInclude):

@code
WITH_ZLIB = [ Builtin-Configure zlib : TOP src zlib ] ;
@endcode

@c Builtin-Configure resolves the root directory as
<code>[ FDirName $($(dir[1])) $(dir[2-]) ]</code> and checks that it exists:

- If the directory does not exist, @c Builtin-Configure returns empty.
- If the directory exists but @c Jamconfigure is missing, it aborts with
  @c Exit.
- Otherwise it clears previous package and component properties, stores
  @c dir in @c <pkg>.TOP, and includes @c <root>/Jamconfigure.
- If <code>[ Package-Targets $(pkg) ]</code> is non-empty after inclusion,
  @c Builtin-Configure persists @c <pkg>.TOP, calls @c Package-Configure, and
  returns the package name.
- If no source targets were registered, it clears @c <pkg>.TOP and returns
  empty. Any @c Exit inside the package @c Jamconfigure aborts configure.
- @c Builtin-Configure prints nothing and does not create library targets or
  probe compilers.

Inside the package's @c Jamconfigure, use @c Builtin-Path to construct
filesystem paths relative to the package wrapper directory without mentioning
@c TOP or the parent's directory tokens:

@code
# src/zlib/Jamconfigure
local target = z ;

if ! $(PRELIB)
{
    target = libz ;
}

Package-SetComponents zlib : zlib ;
Package-SetType-Of zlib : archive ;
Package-SetIncludes-Of zlib : [ Builtin-Path zlib : content ] ;
Package-SetTarget-Of zlib : $(target) ;
@endcode

@c Builtin-Path computes
<code>[ FDirName $($(dir[1])) $(dir[2-]) $(subdirs) ]</code> dynamically from
@c <pkg>.TOP; no separate path variable is stored or persisted. This works
both during @c Jamconfigure (where @c TOP is unset) and during the build
(where <code>SubDir TOP ;</code> sets @c TOP).

@section jam-builtin-page-Descent Including and Building a Builtin Package

A non-empty <code>[ Package-Targets &lt;pkg&gt; ]</code> is how the parent
@c Jamfile detects that a package is source-built. There is no separate
status flag. For each selected builtin, the parent sets package-specific
output properties with @c Builtin-Set and includes the package @c Jamfile
with @c Builtin-SubInclude:

@code
if [ Package-Targets zlib ]
{
    Builtin-Set zlib : OUTPUT_TARGET : $(OUTPUT_TARGET) ;
    Builtin-Set zlib : OUTPUT_OBJECT : $(OUTPUT_OBJECT) ;
    Builtin-SubInclude zlib ;
}
@endcode

@c Builtin-SubInclude calls <code>SubInclude [ Builtin-Top $(pkg) ] ;</code>
and is not a no-op for an unselected package. Because the first token of
@c <pkg>.TOP is the parent's own root variable (@c TOP), the parent's
@c Jamrules gate is already active and no extra gate variable is required.

The package @c Jamfile invokes the ordinary @c SubDir rule with
<code>[ Builtin-Top &lt;pkg&gt; ]</code> followed by any internal source
subdirectory:

@code
# src/zlib/Jamfile
SubDir [ Builtin-Top zlib ] content ;

SubDirHdrs [ Package-Includes-Of zlib ] ;

if [ Builtin-Get zlib : OUTPUT_OBJECT ]
{
    SubDirObjects [ Builtin-Get zlib : OUTPUT_OBJECT ] zlib ;
}

ZLIB_TARGET = [ Package-Targets-Of zlib ] ;

Library $(ZLIB_TARGET) : adler32.c
                         compress.c
                         crc32.c
                         deflate.c
                         infback.c
                         inffast.c
                         inflate.c
                         inftrees.c
                         trees.c
                         uncompr.c
                         zutil.c ;

if [ Builtin-Get zlib : OUTPUT_TARGET ]
{
    MakeLocate $(ZLIB_TARGET) : [ Builtin-Get zlib : OUTPUT_TARGET ] ;
}
@endcode

Expanding <code>[ Builtin-Top zlib ]</code> passes
<code>TOP src zlib content</code> to @c SubDir, which automatically sets
@c SEARCH_SOURCE, @c SUBDIR_TOKENS, and a unique @c SOURCE_GRIST
(@c src!zlib!content) through the standard @c SubDir rule.

Output properties passed via @c Builtin-Set are stored in @c <pkg>.<var>
(for example @c zlib.OUTPUT_TARGET) and are not persisted. They are a
convention between the parent @c Jamfile and the package @c Jamfile; when a
property is unset, Jam locates outputs relative to @c SubDir.

@section jam-builtin-page-Deps Builtin Packages with Dependencies

A builtin package is also a consumer of @ref jam-packages-page "package.jam".
Dependencies must be configured before any builtin package that needs them
(for example @c zlib before @c libpng and @c freetype), so every dependency's
properties are already final when the builtin @c Jamconfigure runs.

The builtin package does not care whether a dependency is builtin, prebuilt,
or system. Its @c Jamconfigure publishes only its own component properties,
direct package names in @c DEPENDS, and direct component edges in @c REQUIRES
or @c DYLD_REQUIRES without copying dependency flags or targets. Its
@c Jamfile expands @c Package-Requirements-Of to compile:

@code
# src/libpng/Jamconfigure
Package-SetComponents libpng : libpng ;
Package-SetType-Of libpng : archive ;
Package-SetIncludes-Of libpng : [ Builtin-Path libpng ] ;
Package-SetTarget-Of libpng : libpng ;
Package-SetDepends libpng : zlib ;
Package-SetRequires-Of libpng : zlib ;

# src/libpng/Jamfile
SubDir [ Builtin-Top libpng ] ;

local deps = [ Package-Requirements-Of libpng ] ;
SubDirHdrs [ Package-Includes-Of $(deps) ] ;
SubDirCcFlags [ FDefines [ Package-Defines-Of $(deps) ] ]
              [ Package-CFlags-Of $(deps) ] ;

if [ Builtin-Get libpng : OUTPUT_OBJECT ]
{
    SubDirObjects [ Builtin-Get libpng : OUTPUT_OBJECT ] libpng ;
}

Library libpng : png.c ... ;

if [ Builtin-Get libpng : OUTPUT_TARGET ]
{
    MakeLocate libpng : [ Builtin-Get libpng : OUTPUT_TARGET ] ;
}
@endcode

A static @c Library target does not link; final consumers collect both
@c libpng and @c zlib through @c Package-Requirements-Of (see
@ref jam-packages-page-Consuming).

@section jam-builtin-page-Selection Selection Order

Presence of a builtin directory alone does not select the package. In a
project's @c Jamconfigure, builtin is typically selected in two situations:

- <b>Override.</b> @c --with-inline-<pkg> is passed on the command line,
  skipping prebuilt and system probes and invoking @c Builtin-Configure
  directly.
- <b>Fallback.</b> Prebuilt and system probes did not find a provider and
  @c Builtin-Configure succeeds.

When builtin is selected, the package-specific @c *-Configure probe is not
called because the builtin @c Jamconfigure already published the package and
component properties. See @ref jam-packages-page-Resolution for the full
configure chain.

@section jam-builtin-page-API Jam Rules

- @c Builtin-Configure ( pkg : dir + ) \n
  Resolves @c SubDir tokens @c dir, clears prior properties, sets @c <pkg>.TOP,
  and includes @c <root>/Jamconfigure. When @c Package-Targets is non-empty,
  persists @c <pkg>.TOP and calls @c Package-Configure, returning @c pkg;
  otherwise clears @c <pkg>.TOP and returns empty.
- @c Builtin-Top ( pkg ) \n
  Returns the @c SubDir token list stored in @c <pkg>.TOP for @c SubDir and
  @c SubInclude.
- @c Builtin-Path ( pkg : subdirs * ) \n
  Computes the filesystem path of the package root (or a subdirectory beneath
  it) from @c <pkg>.TOP.
- @c Builtin-SubInclude ( pkg ) \n
  Includes the package @c Jamfile with
  <code>SubInclude [ Builtin-Top $(pkg) ] ;</code>.
- @c Builtin-Set ( pkg : var : value * ) / @c Builtin-Get ( pkg : var ) \n
  Sets or reads a non-persisted package property @c <pkg>.<var> such as
  @c OUTPUT_TARGET or @c OUTPUT_OBJECT.
