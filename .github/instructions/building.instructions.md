---
description: "Build system & setup"
---

# Building with Jam

- The Pt project uses a custom jam-based build.
- Windows: `jam.bat <Options>`, Linux/macOS: `jam.sh <Options>`.
- `jam.bat` is located in the top level directory.
- All platforms use the same basic jam arguments.
- Some platforms may have additional platform-specific options.
- The examples below use `jam.bat`; substitute `jam.sh` accordingly.
- NEVER assume that the terminal starts in the correct project root.
- ALWAYS change to the repository root that contains `jam.bat` before running
  any configure, switch, build, clean, or verification command.
- NEVER use VS Code tasks (run_task) to build.
- ALWAYS check the exit code of the actual standalone build command to determine build success.
- ALWAYS check the exit code after every build command — no exceptions.
- NEVER rely on build output alone.
- ALWAYS run the build command without piping or otherwise processing its output.
- ALWAYS perform a full global build to verify that dependent modules are not broken.
- NEVER only build the local module or test target.

# Configuring the Build

- Configure debug build:
  `jam.bat configure -sCONFIG=debug --debug`

- Configure release build:
  `jam.bat configure -sCONFIG=release --optimize --debug-info`

- Switch to debug configuration:
  `jam.bat switch debug`

- Switch to release configuration:
  `jam.bat switch release`

- `jam.bat configure <Options>` always creates a new build configuration
- `jam.bat switch <Config>` changes to an existing, previously configured build configuration
- `configure` and `switch` are arguments to the jam command
- `-sCONFIG=<Config>` sets configuration name, determines the output subdirectory
  under `build/<Config>/` and `build/<Config>/obj/`
- Run `jam.bat switch <Config>` before building to confirm the active configuration.
- `--debug` - enable full debug settings, including debug defines, debug symbols,
  and the debug runtime on Windows (`/MDd`).
- `--optimize` - select the toolset-default optimization level without changing
  debug settings or the runtime. Explicit `-sOPTIM=<flags>` overrides the default.
- `--debug-info` - enable debug symbols only (`/Zi` and `/DEBUG` on MSVC, `-g`
  on GCC/Clang), without changing defines, runtime, or optimization.
- `--debug --optimize` is an optimized debug build and still uses debug libraries.
- `--optimize --debug-info` is a release build with symbols and release libraries.
- With neither `--debug` nor `--debug-info`, no debug symbols are requested.
- Verification configurations must use `-sCONFIG=test-*` so normal `debug` and
  `release` configurations and their output directories are not overwritten.

## Prebuilt Dependencies

Third-party libraries (zlib, png, jpeg, FreeType, OpenSSL) can come from a
prebuilt root instead of system or vendrized inline sources.

- `--with-prebuilt` - default `<id>`, use `prebuilt/<id>/` when it exists and
  its `meta/version` equals `PREBUILT_RELEASE`, else download `<id>.tar.gz`
  into it, then configure.
- `--with-prebuilt=<id>` - same, with that explicit identity.
- `--prebuilt-update` - modifier of `--with-prebuilt`. Also check the remote
  SHA-256 and download when it differs from `meta/sha256`. Alone it does not
  select a prebuilt.

`<id>` is `<os>-<arch>-<toolset>[-<abi>]`, e.g. `windows-x64-msvc-md`.
Windows always has an ABI tag. Other OS omit it until an ABI split exists.

- Default cache: `prebuilt/<id>/`
- Release version: `PREBUILT_RELEASE` (default `2026.12.0`), form
  `YYYY.MM.N` (`MM` always two digits, `N` starts at `0` each month).
  Release tag: `PREBUILT_NAME` = `prebuilt-deps-$(PREBUILT_RELEASE)`.
- Fetch URL: `https://github.com/Pt-Framework/Pt/releases/download/$(PREBUILT_NAME)/$(id).tar.gz`
  The checksum is the same URL with `.sha256` appended. It is one line.
  After a download it is stored at `prebuilt/<id>/meta/sha256`.

User overrides still win: `--with-inline-zlib` / `--with-inline-libpng` /
`--with-inline-libjpeg` / `--with-inline-freetype`, and package or component
variables (`-szlib.INCLUDES=...` and the rest). `Prebuilt-Enable` does not
overwrite already set values.

- `--include=<file>` (repeatable) - reads an additional Jam file after
  `Jamlocal`, before configure. Use `?=` assignments so `-s` and `Jamlocal`
  settings keep precedence.

SSL backends: `--with-inline-openssl` / `--with-inline-mbedtls` select
builtin. `--with-openssl` / `--with-mbedtls` select prebuilt or system.
With no SSL flag, configure probes system/prebuilt openssl, then
mbedtls.

Prebuilt manifests follow the CPS component model. `prebuilt.<pkg>.VERSION`,
`COMPONENTS` and `DEPENDS` describe a package. `prebuilt.<component>.TYPE`,
`INCLUDES`, `DEFINITIONS`, `COMPILE_FLAGS`, `LOCATION`, `LINK_LOCATION`,
`REQUIRES`, `DYLD_REQUIRES` and `LINK_FLAGS` describe a component. A
component named like its package is just `<pkg>`. All paths are relative to
the bundle root. Consumers use the common `Package-*` rules, for example
`Package-RuntimeRequirements-Of` and `Package-RuntimeFiles-Of`.

Conan extensions live in `conan/extensions` (install with
`conan config install conan/extensions --target-folder=extensions`). The
`jam-prebuilt` deployer only copies package folders to `<folder>/<package>`.
The `JamPrebuilt` generator renders one package model. Without configuration
it writes `packages.jam` (absolute paths, `?=`) to the generators folder, to
pass with `--include`. With `user.jam_prebuilt:root`, `user.jam_prebuilt:id`
and `user.jam_prebuilt:version` it writes `prebuilt.jam`, `meta/*` and
`<package>/cps/<name>.cps` into the bundle. `user.jam_prebuilt:names` maps
Conan to exported package names, for example `{"pt":"Pt"}`. Pt SDK bundles also
use unchanged CMakeDeps and MSBuildDeps in a shared `cmake/` subfolder
(`user.jam_deployer:generators_folder=cmake`). CMake retains the standard
package name `pt` and `pt::` target namespace. Consumers find `pt-config.cmake`
through that prefix or import `Pt.props` from the bundle root, which imports
`cmake/conan_pt.props`. CPS remains at `Pt/cps/Pt.cps`.

## Pt-Forms UI Selection

- `PT_FORMS_IMPL` is a derived configure output and must not be supplied as user input.
- Use `-sPT_FORMS_PLATFORM=<platform>` only when a variable-based platform override is needed.
- Supported platform flags:
  - `--with-x11`
  - `--with-linux-fb`
  - `--with-linux-drm`
- Supported renderer flags:
  - `--with-direct2d`
  - `--with-gdi`
  - `--with-vulkan`
- Native defaults:
  - Windows: `win32` + `direct2d`
  - Linux: `linux-fb`
  - macOS: `cocoa`
  - Emscripten: `emscripten`
- Removed flags that must no longer be used:
  - `--with-win32-direct2d`
  - `--with-win32-gdi`
  - `--with-win32-raster`

# Building the Artifacts

- To build the currently selected configuration:
  - `jam.bat -q -j6`
  - `-jN` for parallel compilation (N parallel tasks)
  - `-q` to stop on first error

- use higher numbers for `-j` for regular builds
- omit `-j` only for serial output when analyzing build errors
- jam uses file timestamps to determine which files need to be rebuild

# Cleaning the Build

- Remove all build artifacts:
  `jam.bat clean`

# Build Setup

- Jamfiles live next to the source files in their module directory (`src/<Module>/Jamfile`).
- Spaces around `:` and before `;` are required by the Jamfile syntax.
- Comments in Jamfiles use `#`.

The following Jam variables control where build artifacts are placed:
  - Use `MakeLocate <target> : <dir>` in Jamfiles to set the output directory,
  - and `MakeInstall <target> : <dir>` in Jamfiles to set the install destination.

| Use for                      | Build path            | Variable              |
|------------------------------|-----------------------|-----------------------|
| Object files                 | `build/<Config>/obj/` | `PT_OUTPUT_OBJECT`    |
| Executables                  | `build/<Config>/`     | `PT_OUTPUT_TARGET`    |
| Shared libraries             | `build/<Config>/`     | `PT_OUTPUT_TARGET`    |
| Install dest for executables | `deploy/<Config>/`    | `PT_INSTALL_BINDIR`   |
| Install dest for libraries   | `deploy/<Config>/`    | `PT_INSTALL_LIBDIR`   |

# Sub-Directory Specific Setup

Every module Jamfile starts with:

```Jamfile
SubDir PT_TOP src <Module-Name> ;

SubDirHdrs $(PT_TOP)/include ;
SubDirHdrs $(<DEP>_INCLUDES) ; # repeat for each dependency
SubDirObjects $(PT_OUTPUT_OBJECT) <Module-Name> ;
```

- `SubDir` declares the current directory relative to the project root.
- `SubDirHdrs` adds include search paths
- `SubDirObjects` directs object files to `$(PT_OUTPUT_OBJECT)/<Module-Name>/`.

For shared libraries that export a public API, also add:

```Jamfile
SubDirC++Flags [ FDefines <MODULE_NAME>_API_EXPORT ] ;
```

# Executables (Main rule)

Add the `.cpp` files to the `Main` source list after the `:`:

```Jamfile
Main <executable-name> : Source.cpp
                         NewFile.cpp ;
```

- The executable's base name is the first argument for the `Main` rule.
- On Windows, the binary produced by the build automatically gets the `.exe` suffix.

# Shared Libraries (SharedLibrary rule)

Add the `.cpp` files to the `SharedLibrary` source list after the `:`:

```Jamfile
SharedLibrary <library-name> : Source.cpp
                               NewFile.cpp
                               ;
```

- The library's base name is the first argument for the `SharedLibrary` rule.

# Static Libraries (Library rule)

Add the `.cpp` files to the `Library` source list after the `:`:

```Jamfile
Library <library-name> : Source1.cpp
                         Source2.cpp
                         NewFile.cpp
                         ;
```

- The library's base name is the first argument for the `Library` rule.

# Linking Against Internal Libraries (LinkSharedLibraries)

Use `LinkSharedLibraries` to link libraries built within this project:

```Jamfile
LinkSharedLibraries <target-name> : <Dep1> <Dep2> ;
```

- `<target-name>` is the name of a `Main` or `SharedLibrary` target defined in the build.
- `<Dep1>`, `<Dep2>` are `SharedLibrary` target names from this project.
- NEVER use `LinkSharedLibraries` for external/third-party libraries.

# Linking Against External Libraries (LinkLibs / LinkFlags)

Use `LinkLibs` and `LinkFlags` for pre-built external libraries and frameworks:

```Jamfile
LinkLibs <target-name> : $(<DEP>_LINKLIBS) ;
LinkFlags <target-name> : $(<DEP>_LINKFLAGS) ;
```

- The build system provides ready-made variables for each supported external dependency.
- Look up the available variables in the existing Jamfiles or in `Jamconfigure`.
- Only include variables for dependencies the module actually uses.

# Registering a Jamfile

A new module's Jamfile is not discovered automatically. Add a `SubInclude` line
next to the other `SubInclude` lines in the top-level `Jamfile`:

```Jamfile
SubInclude PT_TOP src <Module-Name> ;
```

Sub-directories (e.g. `tests/`) within a module are registered the same way,
but the `SubInclude` goes into the module's own Jamfile, not the top-level one:

```Jamfile
SubInclude PT_TOP src <Module-Name> tests ;
```
