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

The `pt` recipe, the release workflows and the generator's library lookup are
verified for Windows with MSVC and the dynamic runtime only. Linux and macOS
need the recipe validation, the platform flags of the Jam configure call, the
workflow matrix and the smoke test.

### Lockfiles {#lockfiles}

The release workflows create a lockfile when none is committed and publish it
with the bundle. After the first successful release, commit the published
lockfiles as `conan/deps/<id>.conan.lock` to freeze the dependency versions.
