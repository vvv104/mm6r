# 11. Coding standards

## Language and style

- Code, comments, names, log and commit messages — English only (ADR-0009).
- C++20, no compiler extensions. The standard is declared once in `src/CMakeLists.txt`, not in individual targets. C++20 modules are not used (support is uneven).
- clang-format (LLVM base, indent 4, width 110); clang-tidy with the `bugprone-*`, `performance-*`, `modernize-*`, `readability-*` sets (with exclusions in `.clang-tidy`).
- Names: types `PascalCase`, functions and variables `camelCase`, constants `kPascalCase`, private class members `m_camelCase`, fields of public data structs `camelCase` without a prefix.
- Namespaces per module: `mm6r::data`, `mm6r::game` …
- Headers `include/mm6r/<module>/…`, `#pragma once`.
- One class — one header, if the class is public.
- Random numbers: `core::below` with a `std::mt19937`, or `core::Random`; not `std::uniform_int_distribution`, whose numbers differ between the standard libraries: the same seed gives the same world on every platform, in the tests too.

## Errors

- Expected errors (corrupt file, missing data, invalid rules) — `Result<T>` (`std::expected<T, Error>` or our own implementation before C++23), with a message and context (file, offset, JSON path).
- Exceptions are not thrown across module boundaries; inside a module — only for fatal errors.
- Invariant violations — `MM6R_ASSERT` (in release it logs and continues where possible).

## Binary data parsing

- Only via `BinaryReader` with bounds checking; no `reinterpret_cast` on raw buffers.
- Every field of unknown meaning is named `unknownXX` with a comment on what is known about it.
- A reference to the source of format knowledge in the parser's comment (document, format description, observation on data). We write the parser code ourselves (ADR-0008).

## Warnings

- Zero warnings: `/W4 /WX` (MSVC), `-Wall -Wextra -Wpedantic -Werror` (GCC, Clang).
- Warnings are not suppressed (`#pragma warning`, `-Wno-*`, `_CRT_SECURE_NO_WARNINGS` are forbidden). The call is rewritten: `fopen_s` instead of `fopen`, `_dupenv_s` instead of `getenv` — or the call is dropped.

## Paths

- Tracked files contain no machine-specific paths (`C:\Users\...`, `/home/...`). An external path is an environment variable with a fallback path relative to the repository.
- Before every commit `git grep -i "users[.]voron"` returns nothing; CI checks the same.

## Memory and performance

- Explicit ownership: `std::unique_ptr`, values; `shared_ptr` — only for the asset cache.
- In hot paths (rendering, simulation) — no per-frame allocations; arenas and pools.
- Profiling: Tracy (optional, build flag).

## Logging

spdlog, categories per module (`data`, `game.evt`, `render`…), levels configured from the config. Debug logging of EVT events is enabled by a flag.

Every category writes to stderr, to the last 200 lines in memory and to `mm6r.log` (each line at once, the run before kept as `mm6r.old.log`), the first line the version. A crash writes `mm6r-crash-<date>_<time>.txt` with the stack and the last lines. mm6r writes only beside the program, else into `%LOCALAPPDATA%\mm6r`; the files shared with the original where it writes them (ADR-0019).

## Commits and PRs

- Conventional Commits: `feat(data): parse BLV sectors`, `fix(game): door collision`. The message describes only the change: no `Co-Authored-By:` trailers and no "Generated with …" signatures.
- No direct commits to `main`; work in feature branches, merge via PR after green CI on all platforms.
- One PR — one task from the roadmap; the description states which task and how it was verified.
- A format/interface change comes with an edit of the corresponding document (both language versions) in the same PR.
- TDD: interface → tests → code, tests are run at every stage. A failed approach is reverted entirely; no dead code is left behind.

## Own code

Code from other projects (OpenEnroth etc.) is not copied or adapted — we write it ourselves based on knowledge of the formats and the architecture (ADR-0008). Other projects and format descriptions may be read as a source of knowledge about data and behavior. OpenEnroth may be consulted for ideas, but its code is never taken.
