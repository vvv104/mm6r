# Releasing a version

A release is the entire process below, from a green `main` to published packages. The tag is not the end: a release is finished only when all steps are done, not when it is started.

## Versions

- SemVer: `MAJOR.MINOR.PATCH`. Before 1.0 — `0.<milestone>.<patch>` (e.g. `0.9.0` — the alpha after M9).
- The version is set in one place — `project(mm6r VERSION …)` in the root `CMakeLists.txt`.
- The tag is annotated, `vX.Y.Z`.

## CI gates

1. The PR to `main` is green on all platform jobs (Windows MSVC, Linux GCC, Linux Clang, macOS AppleClang, sanitizers).
2. Merge into `main`.
3. `main` is green after the merge: either confirmed without a rebuild because `main` has exactly the files the PR tested, or by a full build (`10-testing.md`).
4. Only after that — the tag.

A tag is never placed on a red or unverified commit. If the tag build fails, the tag is deleted, the fix goes the usual way through a PR, then a new tag with the next `PATCH`.

## Preparation (feature branch `release/vX.Y.Z`, via PR)

- [ ] Version in `CMakeLists.txt` bumped.
- [ ] `CHANGELOG.md`: a section for the version with changes since the previous tag (based on Conventional Commits).
- [ ] Tasks checked off in `docs/en/09-roadmap.md` and `docs/ru/09-roadmap.md`.
- [ ] Documentation in both language versions matches the code.
- [ ] Full tests with data (`MM6R_DATA_PATH`) run locally, result stated in the PR.

## Publishing

- [ ] Tag `vX.Y.Z` on a `main` commit that passed the CI gates; pushing the tag — only with the owner's permission.
- [ ] Until the workflow makes it (M14), the Windows zip is made by hand: `python scripts/package.py` after `cmake --build --preset release`, into `dist/` (ADR-0017: `mm6r.exe` and the MSVC runtime, `mm6r\` with `rules/`, `ui/`, `lang/`, `mm6r-readme.txt`); unpacked into a copy of the game's folder and started before it is given out.
- [ ] The tag-triggered release workflow builds packages: Windows (zip), Linux (AppImage), macOS (dmg), and a `SHA256SUMS` file.
- [ ] Package check: they contain no original data (LOD/Smacker signatures, known names) and no machine-specific paths.
- [ ] GitHub Release created from the tag: the description is the section from `CHANGELOG.md`, packages and `SHA256SUMS` attached.

## Post-publication check

- [ ] Packages downloaded from the release page and run on each OS with original data: main menu, new game, loading a save.
- [ ] Release links and description checked.
- [ ] Problems found — issues; critical ones — a `PATCH` release via this same process.

Only after the last item is the release considered released.
