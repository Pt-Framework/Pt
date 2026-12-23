---
proposal: jam-packages.md
---

# Prebuilt Packages

A prebuilt bundle supplies compiled headers and libraries for one platform and
configuration. The bundle layout, the `prebuilt.jam` manifest, the Jam rules and
the Conan extensions are described in the guide page
[Prebuilt Dependencies](../pages/jam-prebuilt.md). That page is the source
of truth for what is implemented. This proposal records only the design
decisions behind it and the work that remains.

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

## Open items {#open}

### Other platforms {#platforms}

The `pt` recipe, the Pt release workflow and the generator's library lookup are
verified for Windows with MSVC and the dynamic runtime only. The dependencies
workflow also builds the macOS bundles (`macos-arm64-clang`, `macos-x64-clang`),
which have not run yet. Open points there:

- Versioned shared libraries. The generator takes `lib<name>.dylib` as
  `LOCATION`, usually a symlink to the versioned file that carries the install
  name. Jam copies only that one file at deployment, so a consumer may fail to
  load it at run time. The location has to name the file that matches the
  install name (or soname on Linux). On macOS the smoke test compares the
  install name of every `LOCATION` file with its file name and fails on a
  mismatch.
- The Pt recipe, the Pt release workflow and the platform flags of its Jam
  configure call are Windows only.
- Linux has no profile and no workflow entry.

### Lockfiles {#lockfiles}

The release workflows create a lockfile when none is committed and publish it
with the bundle. After the first successful release, commit the published
lockfiles as `conan/deps/<id>.conan.lock` to freeze the dependency versions.
