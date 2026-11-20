# ADR-0007. Dependencies via Conan 2

- **Status:** accepted
- **Date:** 2026-11-20
- **Supersedes:** the choice of vcpkg (manifest mode) in `02-architecture.md`

## Context

We need a single way to obtain third-party libraries on Windows, Linux and macOS, reproducibly in CI and locally. Third-party library sources must not be kept in the repository.

## Decision

All dependencies go through Conan 2: `conanfile.py` at the root, profiles in `conan/profiles/`, the `CMakeToolchain` and `CMakeDeps` generators. Versions are pinned by a lockfile (`conan.lock`). If a package is missing from ConanCenter or outdated, we write our own recipe in `conan/recipes/<name>/`: the recipe downloads the sources from a URL and verifies the hash. Copying sources (vendoring) is forbidden.

## Consequences

- Build: `conan install` → `cmake --preset …` → `cmake --build`.
- Candidates for our own recipes — to check in M0: `bgfx` (how current the ConanCenter version is), `libsmacker`.
- CI caches the Conan cache so dependencies are not rebuilt every time.
