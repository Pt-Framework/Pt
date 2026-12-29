\page installing Installing from Source

\htmlonly
<P>
The Jam build-tool provides a versatile, unified build process across many
platforms including, build-configuration, cross-compilation, automated 
unit-tests, and concurrent execution of build steps. This is a a step-by-step
introduction to the Jam-based build system, demonstrating how to build
the Platinum framework on various platforms. The complete build and installation 
process consists of the following four steps:

<UL>
    <LI>
        <b><a href="#configuring">Configuring the Build</a></b>
    <LI>
        <b><a href="#dependencies">Dependencies</a></b>
    <LI>
        <b><a href="#building">Building</a></b>
    <LI>
        <b><a href="#testing">Build Verification</a></b>
    <LI>
        <b><a href="#installation">Installation</a></b>
</UL>
<P>
\endhtmlonly

The jam tool must always be invoked in the project root, where the files
named 'Jamconfigure', 'Jamrules' and 'Jamfile' are located. The scripts
jam.bat on Windows and jam.sh on POSIX hosts start the installed core
binary and may build it the first time they run.
Most examples will use the posix shell script when commands are shown. On
Windows hosts you can use the script 'jam.bat' with exactly the same arguments.

@section configuring Configuring the Build

The first thing that needs to be done is to configure the build. In this step,
tests will be run to detect what features the target platform offers. Tests
may fail if requirements are not met, in which case additional preparations
must be taken like installing additional system headers or libraries. To 
configure the build with default build options, simply change to the project
root directory and execute the appropriate build script with the 'configure'
target. The command below configures the project on Windows when executed 
from a command shell:

@code
jam.bat configure
@endcode

Accordingly, on POSIX systems, a script named jam.sh can be used to configure
the build:

@code
./jam.sh configure
@endcode

Note, that after a checkout the jam script might need to be made executable
with the chmod command (chmod +x ./jam.sh). 

During configuration, all build options will be printed out. Most of them 
can be changed and you can repeat the configure step as often as you like, 
until the configuration matches your needs.

Debug settings, optimization, and debug information are selected independently
during configuration. The option '--debug' enables full debug settings,
including debug defines, debug information, and the debug runtime on Windows
(/MDd). The option '--optimize' selects the toolset-default optimization level
without changing debug settings or the runtime. The option '--debug-info'
enables debug information only, without changing defines, runtime, or
optimization.

To configure a release build with optimization and debug information, use:

@code
./jam.sh configure --optimize --debug-info
@endcode

Debug builds normally use '--debug'. Combining '--debug --optimize' creates an
optimized debug build that still uses the debug runtime and debug libraries.
Adding '--debug-info' to '--debug' is allowed but does not add further debug
information. With none of these options, the build uses non-debug settings,
without debug information or optimization.

The other build options are set by setting jam variables on the command line
or setting environment variables with the same names. When jam is invoked, 
all environment variables will be available as jam variables in the build 
scripts. A jam variable can be set with the command line option -s followed 
by a variable/valuepair separated by the equal sign (-sVARIABLE=VALUE). 
For example, if you do not like the flags used for optimization you can set
the OPTIM variable. The following example sets the compiler flags used for
optimization to -O3:

@code
./jam.sh configure -sOPTIM=-O3
@endcode

If multiple toolsets are installed on the build host, one can be selected by
setting the TOOLSET build option. Possible toolsets are vc8, vc9, vc10, gcc, 
qcc, xlc and sunpro. The default toolset on a Unix host may not be gcc, but 
the compiler/linker of the respective vendor. For example, the default toolset
on AIX is the XLC compiler and the default toolset on Solaris is the Sun 
Workshop compiler. The GNU compiler can be used instead of the systems default
compiler by setting the option TOOLSET to 'gcc' explicitly:

@code
./jam.sh configure -sTOOLSET=gcc
@endcode

On windows systems you can also select a specific visual studio compiler if
more than one version of visual studio is installed. The following example
selects the Visual Studio 2008 compiler:

@code
jam.bat configure -sTOOLSET=vc9
@endcode

The build options TARGET_OS and TARGET_OSPLAT need to be set for cross
compiling. Possible values for the target operating system are nt, linux,
macosx, qnxnto, or emscripten. Possible values for the target CPU platform
are x86, x86_64, ppc, arm, mips, sh4, sparc, or wasm32.

QNX targets can be cross compiled on both, QNX and windows build hosts. In 
the first case, only the TARGET_OSPLAT option needs to be set, in the latter
case the TARGET_OS also needs to be set. The following command can be used
on a windows host to build for QNX on PowerPC CPUs:

@code
jam.bat configure -sTARGET_OS=qnxnto -sTARGET_OSPLAT=ppc
@endcode

WebAssembly targets are built by cross-compiling with the Emscripten toolchain.
Set TARGET_OS to 'emscripten' when configuring. The optional EMSDK variable
can be used to point to the Emscripten SDK installation if it is not already
set up in the environment:

@code
./jam.sh configure -sTARGET_OS=emscripten -sEMSDK=path/to/emsdk
@endcode

After building, run the resulting program with @c emrun. Make sure the
Emscripten environment is active first by sourcing @c emsdk_env.sh (or
@c emsdk_env.bat on Windows) from the SDK directory.

@note WebAssembly builds require all objects to be heap-allocated. SIDE
modules and MAIN modules have separate stacks that are not properly synced,
so objects must not be allocated on the stack across module boundaries.
The Emscripten flags @c -sASSERTIONS=2, @c -sSAFE_HEAP=1 and
@c -sSTACK_OVERFLOW_CHECK are only supported with static linking.

A configure run can be stored under a name with @c -sCONFIG. The name becomes
the suffix of a saved Jamrules copy, for example Jamrules.debug. That copy can
be made active later without running the configure tests again:

@code
jam.bat configure -sCONFIG=debug --debug
jam.bat switch debug
@endcode

@code
./jam.sh configure -sCONFIG=debug --debug
./jam.sh switch debug
@endcode

@c jam status prints the name of the configuration that is currently in
Jamrules:

@code
jam.bat status
@endcode

@code
./jam.sh status
@endcode

@section dependencies Dependencies

Platinum resolves third-party dependencies such as zlib, libpng, libjpeg,
FreeType, and SSL backends (OpenSSL or mbedTLS) during configure. Dependencies
can come from the system, from a prebuilt dependency bundle, from explicit
@c -s or @c --include overrides, or from inline source trees in @c src/. See
@ref jam-packages-page, @ref jam-builtin-page, and @ref jam-prebuilt-page for
the underlying Jam mechanisms.

@subsection prebuilt_dependencies Prebuilt Dependencies

Prebuilt bundles are stored under @c prebuilt/<id> in the repository root and
are enabled with @c --with-prebuilt. When the matching folder is already
present and its @c meta/version matches @c PREBUILT_RELEASE, configure uses it
offline; otherwise it downloads the archive from GitHub Releases:

@code
jam.bat configure --with-prebuilt
./jam.sh configure --with-prebuilt
@endcode

An explicit bundle identity pins the folder under @c prebuilt:

@code
./jam.sh configure --with-prebuilt=windows-x64-msvc-md
./jam.sh configure --with-prebuilt=macos-arm64-clang
@endcode

On Windows, the identity appends a C runtime suffix: @c mdd for debug builds
without optimization, and @c md otherwise. Other operating systems omit the
ABI suffix and share one folder between debug and release builds.

The download uses the release tag @c PREBUILT_NAME, formed as
@c prebuilt-deps- followed by @c PREBUILT_RELEASE (default @c 2026.12.0, giving
@c prebuilt-deps-2026.12.0), with archive URL:

@verbatim
https://github.com/Pt-Framework/Pt/releases/download/<PREBUILT_NAME>/<id>.tar.gz
@endverbatim

- To stay offline with a locally installed bundle older than the default
  @c PREBUILT_RELEASE, pass its @c meta/version explicitly:
  @code
  ./jam.sh configure --with-prebuilt -sPREBUILT_RELEASE=<installed version>
  @endcode
- To check the server for an updated archive when the folder already exists,
  add @c --prebuilt-update (modifies @c --with-prebuilt only; fails configure
  if the server cannot be reached):
  @code
  ./jam.sh configure --with-prebuilt --prebuilt-update
  @endcode
- Explicit package variables set via @c -s, environment variables, @c Jamlocal,
  or @c --include=<file> always take precedence over the bundle:
  @code
  ./jam.sh configure --with-prebuilt -szlib.INCLUDES=/opt/zlib/include
  ./jam.sh configure --with-prebuilt --with-inline-zlib
  @endcode

@subsection inline_dependencies Inline Source Libraries and Resolution Order

Flags @c --with-inline-zlib, @c --with-inline-libpng, @c --with-inline-libjpeg,
and @c --with-inline-freetype skip prebuilt and system discovery and build the
corresponding library from sources in @c src/. Without an inline flag,
configure looks for zlib, libpng, libjpeg, and FreeType in this order:

@verbatim
--with-inline-<pkg>  ->  Builtin-Configure
        |
        |  else
        v
Prebuilt-Enable (only with --with-prebuilt)  ->  *-Configure <pkg>
        |
        |  else
        v
Builtin-Configure fallback
@endverbatim

@subsection ssl_backends SSL Backends

OpenSSL and mbedTLS are the backends for @c Pt-Ssl. Inline source builds run
only when requested explicitly with @c --with-inline-openssl or
@c --with-inline-mbedtls. The options @c --with-openssl and @c --with-mbedtls
select the corresponding prebuilt or system backend. When no SSL flag is
given, configure probes OpenSSL first, then mbedTLS, and falls back to
@c nossl.


@section building Building

All artefacts that are created during the build process are refered to as
'targets'. A target can be a binary file, such as a executable, or a so-called
pseudo-target, which usually references other targets. All targets form
a dependency tree. If jam is invoked to build a target, all dependencies
will be resolved automatically and be built first. If jam is invoked without 
any further options, all targets will be built:

@code
./jam.sh
@endcode

To build a specific target of the project simply invoke jam with a target 
name. The following command will build the target libPt.so and all its 
dependencies:

@code
./jam.sh libPt.so
@endcode

To completely rebuild a target and its dependencies, the command line 
parameter -a can be passed to jam. The option -a can be used with 
or without a specific target. Thus the following command will rebuild 
the whole project:

@code
./jam.sh -a
@endcode

The pseudo-target 'clean' plays a special role in the jam build system. All
artefacts that are created during the build process are dependents of
the 'clean' peseudo-target. When jam is invoked with the target clean, all 
artefacts will be deleted if they exist. Therefore the following command
will remove all artefacts that were created by a build with default options:

@code
./jam.sh clean
@endcode

Finally, two command line options can make the build more convenient. You can
use the command line option '-jN' to specify how many actions should be 
executed in parallel, where N is the maximum number of parallel actions 
(e.g. -j2 to use up to two CPUs). The command line option '-q' will stop 
the build when the first error is encountered.

@section testing Build Verification

The pseudo-target 'test' causes jam to build all unit-tests and execute them.
This will not work for cross compiling for obvious reasons. If a unit-test 
fails the whole build will be reported to have failed. The target test is 
not a dependent of the target all, so unit-tests are not built and executed 
by default. The following example builds the whole projects and executes 
the unit-test.

@code
./jam.sh test
@endcode

@section installation Installation

Installation of the built artifacts is performed by the means of a
pseudo-target 'install'. With default settings, no real installation will
be performed, but the relevant files will only copied to a directory named
'deploy'. If you dare to copy files to your system directories you can set
the PT_INSTALL_DIR (root directory of the installation), PT_INSTALL_BINDIR 
(directory to install programs), PT_INSTALL_INCLUDEDIR (directory to install
header files) and PT_INSTALL_LIBDIR (directroy to install libraries) at 
configuration time. The following commands will install the files in the 
'/opt/Pt' directory:

@code
jam.sh configure -sPT_INSTALL_DIR=/opt/Pt <other options>
jam.sh install
@endcode

This means that a directory named Pt will be created with three subdirectories
named 'include', 'lib' and 'bin'. As you may have guessed, INSTALL_DIR is used
as the base for the other variables INSTALL_BINDIR, INSTALL_INCLUDEDIR and
INSTALL_LIBDIR. Alternatively, you can set the three latter variables to
separate directories to have full control of the installation.
