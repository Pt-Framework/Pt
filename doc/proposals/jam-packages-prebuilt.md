---
proposal: jam-packages.md
---

# Prebuilt Packages

A prebuilt bundle supplies compiled headers and libraries for one platform and
configuration. The bundle layout, the `prebuilt.jam` manifest, the Jam rules and
the Conan extensions are described in the guide page
[Prebuilt Dependencies](../pages/jam-prebuilt.md); the common package interface
is described in [Jam Packages](../pages/jam-packages.md) and source-built
packages in [Builtin Packages](../pages/jam-builtin.md). Those pages are the
source of truth for what is implemented. This proposal records only the design
decisions behind prebuilt bundles and the work that remains.

## Design decisions {#decisions}

- The manifest follows the CPS component model and uses the variables of
  `jam/lib/package.jam`. Prebuilt and source packages are indistinguishable for
  consumers.
- One Conan generator, `JamPrebuilt`, builds one model of the host packages from
  `cpp_info` and the requirement traits. Renderers produce `packages.jam`
  (absolute paths), `prebuilt.jam` (bundle-relative paths) and CPS documents.
  Keeping them together keeps the Jam and CPS descriptions consistent.
- Conan `requires`, `compile_requires` and `link_requires` collapse into Jam
  `REQUIRES`. Shared dependencies that only the loader needs map to
  `DYLD_REQUIRES`. CPS keeps the distinction. The merge only adds includes or
  link inputs, never loses a runtime dependency.
- Conan hands dependencies to Jam through the generic `--include=<file>` option
  of the Jambase, not through a Conan-specific feature in the build system.
- The deployer handles only layout. Metadata comes from the generator, so each
  works with other deployers and generators.

## Pt Conan Recipes and Release Workflows {#workflows}

The Pt repository hosts the Conan extensions in `conan/extensions`, the
dependency bundle recipe in `conan/deps`, and the framework recipe in `conan`.
The `pt` recipe passes its dependencies to Jam via `JamPrebuilt` and
`--include=<generators folder>/packages.jam`.

The workflows `release-pt-deps.yml` and `release-pt.yml` share the composite
action `.github/actions/setup-conan`, which installs Conan, the build tools,
and the extensions. Both build the Windows variants `md` and `mdd`:

- The dependencies workflow installs `conan/deps` with the `jam-prebuilt`
  deployer and the `JamPrebuilt` generator and publishes the archive, its
  checksum, and the Conan lockfile. A committed
  `conan/deps/<id>.conan.lock` freezes the versions.
- The Pt workflow builds the `pt` recipe with `conan create`, then installs
  `pt` with the deployer, `JamPrebuilt`, `CMakeDeps`, and `MSBuildDeps`. The
  bundle contains Pt and its dependencies, with the CMake files in `cmake` and
  `Pt.props` at the root. The package `pt` is exported as `Pt`
  (`user.jam_prebuilt:names={"pt":"Pt"}`).

Both workflows unpack the archive like a download and run
`.github/scripts/validate-prebuilt.ps1`. The script checks the metadata and
CPS documents and lets `jam configure` take dependencies from the bundle,
failing if any expected package falls back to builtin sources.

## Open items {#open}

### Other platforms {#platforms}

The `pt` recipe, the Pt release workflow and the generator's library lookup are
verified for Windows with MSVC and the dynamic runtime only. The dependencies
workflow also builds the macOS bundles (`macos-arm64-clang`, `macos-x64-clang`).
The arm64 bundle ran through the smoke test and was inspected: the archive keeps
the symlinks, contains no AppleDouble entries, and every `LOCATION` names the
file of the install name. The x64 bundle was not inspected. Open points there:

- Versioned shared libraries. Jam copies only the `LOCATION` file at
  deployment and a consumer loads the library by its install name, so that file
  must carry the install name. On macOS the generator reads the install name
  (`LC_ID_DYLIB`) of `lib<name>.dylib` and sets `LOCATION` to the file of that
  name and `LINK_LOCATION` to `lib<name>.dylib`. The smoke test compares the
  install name of every `LOCATION` file with its file name. Linux needs the same
  with the ELF soname.
- The Pt recipe, the Pt release workflow and the platform flags of its Jam
  configure call are Windows only.
- Linux has no profile and no workflow entry.

### Lockfiles {#lockfiles}

The release workflows create a lockfile when none is committed and publish it
with the bundle. After the first successful release, commit the published
lockfiles as `conan/deps/<id>.conan.lock` to freeze the dependency versions.
