# Releasing a version

A release is the entire process below, from a green `main` to published packages. The tag is not the end: a release is finished only when all steps are done, not when it is started.

## Versions

- SemVer: `MAJOR.MINOR.PATCH`. Before 1.0 — `0.<milestone>.<patch>` (e.g. `0.9.0` — the alpha after M9).
- The version is set in one place — `project(mm6r VERSION …)` in the root `CMakeLists.txt`.
- The tag is annotated, `vX.Y.Z`. A beta before a milestone is closed is `vX.Y.Z-beta.N` (the first: `v0.9.0-beta.1`); CMake keeps `X.Y.Z`, which takes numbers only, and the release is marked a pre-release.

## CI gates

1. The PR to `main` is green on all platform jobs (Windows MSVC, Linux GCC, Linux Clang, sanitizers); macOS AppleClang is not built for pull requests (`10-testing.md`).
2. Merge into `main`.
3. `main` is green after the merge: either confirmed without a rebuild because `main` has exactly the files the PR tested, or by a full build (`10-testing.md`).
   Then CI run by hand on `main` (Actions, CI, Run workflow) is green with macOS AppleClang too.
4. Only after that — the tag.

GitHub holds `main` to this (its branch protection, set by the owner): nothing reaches it but through a pull request, which merges only by rebase, keeps the history straight, and waits for Repository checks, Windows MSVC, Linux GCC and Linux Clang; macOS AppleClang is not required, its runners being often not to be had, but waited for as the rest. No force push, no deletion of `main`. The owner may pass over it in need.

A tag is never placed on a red or unverified commit. If the tag build fails, the tag is deleted, the fix goes the usual way through a PR, then a new tag with the next `PATCH`.

## Preparation (feature branch `release/vX.Y.Z`, via PR)

- [ ] Version in `CMakeLists.txt` bumped.
- [ ] `CHANGELOG.md`: a section for the version with changes since the previous tag (based on Conventional Commits).
- [ ] Tasks checked off in `docs/en/09-roadmap.md` and `docs/ru/09-roadmap.md`.
- [ ] Documentation in both language versions matches the code.
- [ ] Full tests with data (`MM6R_DATA_PATH`) run locally, result stated in the PR.

## Publishing

- [ ] Tag `vX.Y.Z` on a `main` commit that passed the CI gates; pushing the tag — only with the owner's permission.
- [ ] The tag-triggered release workflow (`.github/workflows/release.yml`) builds nothing and tests nothing again: it takes the `mm6r.exe` that CI built on GitHub's runner for the tag's code and kept (the key of the code, `scripts/code_key.py`, the same for a commit that changed only the changelog or the documents), from a run that passed on every platform, and packs the Windows zip: `scripts/package.py` (ADR-0017: `mm6r.exe` and the MSVC runtime, `mm6r\` with `rules/`, `ui/`, `lang/`, `mm6r-readme.txt`), never on a developer's machine, whose paths the libraries' file names would carry into the program. No such run (code that did not go through CI) — no release: the code goes through a PR first. Linux (AppImage) and macOS (dmg) packages come in M14; until then `scripts/build.sh` makes a `.tar.gz` and a zipped `mm6r.app` by hand (`building.md`).
- [ ] Package check, in the workflow: `scripts/check_package.py`: no original data (LOD/Smacker signatures, known names), no debug symbols (`.pdb`) and no path of a home directory but the runner's.
- [ ] The workflow creates the GitHub Release from the tag: the description is the version's section of `CHANGELOG.md`, the zip and `SHA256SUMS` attached.
- [ ] The workflow keeps the program's PDB, which CI kept with it, in a draft release `symbols-vX.Y.Z` with that `mm6r.exe`, its description naming the commit the program's title names (CI built GitHub's merge of the pull request, a commit no history keeps) and the one the tag is on: only those who may write to the repository see a draft, it never expires, and it reads the offsets of the version's crash reports (ADR-0019). It is never published (publishing would create the tag `symbols-…`). The program holds only the PDB's name, no path of the build machine (`/PDBALTPATH`).
- [ ] The zip from the release page unpacked into a copy of the game's folder and started.

## Post-publication check

- [ ] Packages downloaded from the release page and run on each OS with original data: main menu, new game, loading a save.
- [ ] Release links and description checked.
- [ ] Problems found — issues; critical ones — a `PATCH` release via this same process.

Only after the last item is the release considered released.
