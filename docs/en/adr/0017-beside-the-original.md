# ADR-0017. mm6r lies beside the original

- **Status:** accepted (the user's decision)
- **Date:** 2026-12-17
- **Supersedes:** in 02, the `config.toml` in the user's folder; in the roadmap (M14), the settings and the files mm6r writes in the user's folder of the system

## Context

The beta is given out as a zip, without an installer. The player has the original in a folder of its own, often with GrayFace's patch, whose settings are in `mm6.ini` beside `MM6.exe`. Until now mm6r found the game by an argument or `MM6R_DATA_PATH`, read its own files from the source tree and kept its settings in JSON files beside the program.

## Decision

- `mm6r.exe` is put into the game's folder, beside `MM6.exe`. With no argument and no `MM6R_DATA_PATH`, the game's folder is the program's own when it holds the game (`data/icons.lod`, any letter case). The argument and the variable stay, before it.
- mm6r's own files (`rules/`, `ui/`, `lang/`) lie in the folder `mm6r\` beside the program; when it is not there (a build of the source tree), they are the source tree's: the nearest folder at or above the program that holds `rules/mm6.json`, found as it starts, so that no path of the build machine is written into the program (`app::sourceTreeAbove`). What mm6r writes of its own (the images made once, `mm6r-ui`, the notes of F6 and of slow frames) goes into the same `mm6r\` (beside the program for a build).
- The settings are the section `[mm6r]` of the game's `mm6.ini`, shared with the original: the patch reads only its `[Settings]`, mm6r reads and writes only `[mm6r]` and leaves every other line of the file as it is. The section is added on the first start, from `ui/mm6r.ini`, with a comment under each setting (the original's way: ` ; ...` under the key): the window, and every command's keys by name. A build run on a game elsewhere (by the argument or the variable) keeps them in `mm6r.ini` beside the program instead, so that a game used for checks stays as it was.
- The saves stay in the game's `Saves` (ADR-0015).
- Where the game's folder or `mm6r\` may not be written (`Program Files`), ADR-0019 says where mm6r writes instead.
- The zip (`scripts/package.py`) holds `mm6r.exe`, the MSVC runtime it needs (app-local, until the static runtime of M14), `mm6r\` with `rules/`, `ui/`, `lang/`, and `mm6r-readme.txt`; nothing of the original.

## Consequences

- One folder to unpack into; nothing of the original is changed but the added section of `mm6.ini` and the saves made.
- `ui/display.json`, `ui/controls.json` and `mm6r-display.json` are gone: the section as shipped is their defaults, the player's section is over it. The frame rate is not a setting (F12).
- A setting the patch has too (its keys of quick save, inventory, mouse look) is not read from `[Settings]` (the user's decision): the patch keeps key codes, mm6r key names, and the two games use their keys differently (the patch's F11 is quick save, mm6r's full screen); each game keeps its own keys.
- The M14 task of one file (own data built into the exe) stays: it removes `mm6r\rules`, `ui`, `lang`, not the place.
