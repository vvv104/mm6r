# CLAUDE.md — mm6r (a Might and Magic VI remake)

> The project name is **mm6r**.
> The trademarks "Might and Magic", "Enroth", "3DO" and "Ubisoft" are **not used** in the name, icons or code.

## What this project is

Our own C++ engine that runs **Might and Magic VI: The Mandate of Heaven** with entirely new graphics.

- Story, maps, quests, texts, mechanics and balance are **read from the original game files** of the player's copy.
- All graphics are our own: HD textures, 3D models instead of sprites, a new overlay UI that keeps the original window layout and content.
- An additional **enhanced** rules mode: Grandmaster and per-class mastery caps.

Full description: `docs/en/00-vision.md`. Work order: `docs/en/09-roadmap.md`.

## Hard rules (never break)

1. **Never commit original game files** or anything extracted from them: `.lod`, `.snd`, `.vid`, `.smk`, `.bin`, `.txt` tables, `.evt`, `.str`, disc images, exported images, sounds, map dumps. They are in `.gitignore`. Original data, disc images included, live outside the repository (the local data directory is given by `MM6R_DATA_PATH`). A test that needs original data reads it from the path in `MM6R_DATA_PATH` and is **skipped** when the variable is not set.
2. **Do not hand-copy texts, names or numbers from the original into the code** (dialogues, titles, tables). All of it is read from the data at runtime. Exception: mechanics that are not in the data (hard-coded in the exe) are described in `rules/mm6.json` as mechanics facts, without texts.
3. **Own code only.** Code comes from knowledge of the formats and the architecture; never copy or adapt code from reference projects. OpenEnroth may be consulted for ideas (approaches, meaning of format fields, behaviour of mechanics), but its code is never taken — no copying, adapting or line-by-line translation (ADR-0008).
4. Game rules are data (`rules/*.json`), not code. New numbers and levels go into JSON; the engine only knows effect types.
5. Any architectural decision that changes a document in `docs/` comes with an edit of that document or a new ADR in `docs/en/adr/` and `docs/ru/adr/`.

## Rules

- All code, comments, identifiers, log messages, commit messages, PRs, `CLAUDE.md` and `README.md` in **English only**.
- Documentation exists in two versions with the same structure: `docs/en/` (English) and `docs/ru/` (Russian translation). This is the only place where Russian is allowed. A change to a document is made in both versions in the same commit (ADR-0009).
- The game UI is multilingual. The reference is the English version of the original game. Game texts come from the player's data; our own UI strings come only from keys in `lang/<language>.json` (base: `lang/en.json`) — never hard-coded. Localization itself is deferred to milestone M13.
- **Never commit to `main` or push without the user's permission.** Commits
  to a feature branch are allowed. CI gates every merge and release:
  PR green (all platform jobs) → merge (always "Rebase and merge": `main` stays one line, no merge commits) → `main` green → only then a tag;
  the rest of the release is `docs/en/release.md`, and it is finished, not started.
- **TDD**: interface, then tests, then code; run tests at each stage.
- **Revert failed attempts**: no dead code from approaches that did not work.
- The C/C++ standard is declared once, in `src/CMakeLists.txt`; never per target.
- **Zero warnings, never suppressed** (/W4 /WX, -Werror stay; rewrite the call:
  `fopen_s` over `fopen`, `_dupenv_s` over `getenv`, or drop it).
- **No vendored third-party sources**: dependencies through Conan (ADR-0007).
- **No machine-specific paths in tracked files** (no `C:\Users\...`, `/home/...`):
  an environment variable with a repository-relative fallback; before every
  commit `git grep -i "users[.]voron"` must return nothing.
- **No session links in the history**: commit messages and PR bodies contain only
  what the change is — no `Co-Authored-By:` trailer, no "Generated with Claude Code" credit.

## How to work on a task

1. Find the current milestone in `docs/en/09-roadmap.md` and take the first open task.
2. Read the documents it refers to (the references are in the task).
3. State a short plan; if the task changes a module interface, update the document first (both languages).
4. Work in small steps on a feature branch, TDD: interface → tests → code (`docs/en/10-testing.md`).
5. Build and run the tests on your platform; zero warnings.
6. Tick the task in the roadmap (`- [x]`, both languages), commit with Conventional Commits (`feat(lod): ...`).
7. Unclear behaviour of the original → an entry in `docs/en/open-questions.md` (and `docs/ru/`), not a guess in the code.

## Commands

```bash
conan install . -pr:a conan/profiles/dev --output-folder=build/dev --build=missing   # dependencies
cmake --preset dev            # configure (Debug, tests, tools)
cmake --build --preset dev    # build
ctest --preset dev            # tests (with data: MM6R_DATA_PATH=/path/to/mm6)
conan install . -pr:a conan/profiles/release --output-folder=build/release --build=missing
cmake --preset release && cmake --build --preset release
python scripts/check_repository.py   # no original data, no machine-specific paths
./build/dev/apps/mm6r/mm6r [--map=d01.blv] [--party=save.mm6] [--at=x,y,z,yaw] [--ticks=N] [--learn=S,S,...|all] [--give=I,Iu,Ib,...] [--god] [--check-log] [--renderer=d3d12|d3d11|vulkan|opengl|metal] [--card=N] [--console] [--frames=N] [--press=P] [--shot=frame.png] [/path/to/mm6]   # run the game (a new game in New Sorpigal, or on --map; --party plays on from an original save where it was made; --at puts it at a place of the map, --ticks sets the time; --learn teaches every character the spells of those numbers at Master; --give puts the items of those numbers of ITEMS.TXT into the bags, the first character's first, u after one not identified, b broken; --god keeps the party from any harm; --check-log writes to the program's log every two seconds what of the party changed with no entry of the log of the actions; F6 adds such options for where the party is to mm6r-spot.txt beside the program; --renderer takes that graphics API alone, to reproduce a player's case; --card=N draws on the N-th graphics card of the log's list; every option but --renderer (and the game's folder) is in local builds only (MM6R_DEVELOPER_OPTIONS, off in the ci preset that players' zips come from); --console opens a console of its own (the program has none on Windows; started from a terminal it logs there, and PowerShell does not wait for it: Start-Process -Wait); the log is mm6r.log beside the program, a crash writes mm6r-crash-<date>_<time>.txt (ADR-0019); --press presses keys or MouseLeft/MouseRight at the start and --shot saves a frame and quits (with --frames=N every frame from the first, f-0001.png on), for checks; data from the argument or MM6R_DATA_PATH; P the character window; Esc quits)
./build/dev/tools/mm6viewer/mm6viewer [--no-interface] [--hour=H] /path/to/mm6 [textures|icons|sprites|animations <name> | maps <name> [x y z yaw]]   # asset and map browser
```

The presets use Ninja. On Windows, run CMake from a Visual Studio developer
shell (or after `build/<preset>/conanvcvars.bat`) so that MSVC is on `PATH`.
`clang-format` 20.1.8 and `clang-tidy` 20 match CI. CI does not run clang-tidy:
`scripts/linux_check.sh --tidy` runs it by hand before a pull request is merged
(`scripts/linux_check.sh` alone, before a push, is the Linux Clang job without it).

## Stack

C++20 · CMake ≥ 3.28 + presets · Conan 2 · SDL3 · bgfx · glm · nlohmann/json · zlib · fmt + spdlog · doctest · Dear ImGui (debug only) · cgltf · stb_image · miniaudio · libsmacker.
Details and rationale: `docs/en/02-architecture.md`, `docs/en/adr/`.

## Documentation map

Every file exists as `docs/en/<file>` and `docs/ru/<file>`.

| File | Contents |
| --- | --- |
| `00-vision.md` | Concept, goals, non-goals, success criteria |
| `01-scope-and-legal.md` | What comes from the original, what is ours, legal scheme |
| `02-architecture.md` | Modules, dependencies, threads, repository layout |
| `03-data-formats.md` | MM6 file formats: LOD, textures, sprites, maps, events |
| `04-rules-and-skills.md` | Rules model, skills, classes, mm6/enhanced modes |
| `05-rendering.md` | bgfx rendering: world, materials, lighting, models |
| `06-ui-overlay.md` | Overlay UI on top of the full-screen world; multilingual UI |
| `07-asset-pipeline.md` | Graphics replacement: manifest, formats, upscaling, 3D |
| `08-gameplay-systems.md` | Party, combat, AI, magic, events, time, saves |
| `09-roadmap.md` | Milestones M0–M14 with tasks and acceptance criteria |
| `10-testing.md` | Test strategy, golden tests, CI |
| `11-coding-standards.md` | Code style, errors, warnings, logging, performance |
| `release.md` | Release process |
| `reference-run.md` | Running the original from disc images for comparison |
| `adr/` | Architecture decision records |
| `open-questions.md` | Open questions and unknown behaviour of the original |
| `coverage.md` | What the original does against what mm6r does: the gaps, the decisions to take |
| `deviations.md` | Game mechanics where the exe differs from the original's intent, or mm6r from the exe, and what was decided |
| `glossary.md` | Terms |
