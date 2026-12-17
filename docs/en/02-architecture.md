# 02. Architecture

## Principles

- **Data separate from code.** Original data is read by the `data` layer and converted into our own `core` structures; beyond that, nobody sees it in raw form.
- **Simulation separate from presentation.** `game` knows nothing about bgfx or SDL; render and UI read the world state but do not change it directly — only through commands.
- **Deterministic simulation.** Fixed logic step (see "Main loop"), our own PRNG with the seed stored in the save. This gives reproducible tests and replays.
- **Replaceable assets.** Every visual resource goes through `assets::Resolver`: art pack first, then fallback to the original data.

## Modules

```
apps/mm6r ──► app ──► ui ──► render ──► platform
               │      │        │
               │      └──► game ◄──┘(read-only)
               │            │
               └──► assets ─┴──► rules ──► core
                     │                     ▲
                     └──► data ────────────┘
tools/mm6tool ──► data, assets, core
```

| Module | Purpose | Depends on |
| --- | --- | --- |
| `core` | Base types, math (glm), IDs, PRNG, errors (`Result<T>`), logging, file system (VFS) | — |
| `data` | Reading original MM6 formats: LOD, palettes, textures, sprites, ODM/BLV/DDM/DLV, EVT/STR, text and binary tables | core |
| `rules` | Loading and merging `rules/*.json`, validation, `Ruleset` | core, data |
| `assets` | Art pack: manifest, loading HD textures and glTF, `Resolver` with fallback to `data`; meshes of the original maps (`buildIndoorMesh`) | core, data |
| `game` | Simulation: world, party, characters, items, monsters, AI, combat, magic, events, time, saves | core, data, rules |
| `platform` | SDL3: window, input, audio device, file dialogs, user paths | core |
| `render` | bgfx: world, models, materials, lighting, shadows, post-processing, debug drawing | core, assets, platform |
| `audio` | miniaudio: effects, 3D sound, music; source — original sounds or replacements | core, data, platform |
| `ui` | Overlay UI: windows, widgets, markup, strings by key (`lang/*.json`) | core, assets, render, game |
| `app` | Main loop, states (menu, party creation, game, loading), configuration | everything |
| `tools/mm6tool` | CLI: unpacking, inventory, conversion, map validation | core, data, assets |
| `tools/totalcmd` | Plugin of Total Commander (Windows): the original's archives and saves as directories | tools/mm6tool |
| `tools/mm6viewer` | ImGui viewer for maps, models and textures (debug) | core, data, assets, platform, render |

The dependency direction is strict; CMake targets declare dependencies explicitly, cycles are forbidden.

## Main loop and time

- Logic: fixed step of 1/60 s (`kSimHz = 60`). The original measures game time in "ticks" (128 ticks = 1 game minute in MM6/7 — **verify** for MM6); the conversion is encapsulated in `game::Clock`.
- Render: variable rate, pose interpolation between simulation steps.
- State in M5 (`game/fixed_step.h`): `game::FixedStep` turns the time between frames into whole steps of 1/60 s and keeps the rest for the next frame; a frame later than 15 steps (a quarter of a second: a stall, a dragged window) drops the rest instead of catching up. The party and the doors move only in these steps; the camera is placed between the party's last two placements as far as the time has gone past the last step (`game::interpolate`: the position along the line, the yaw the short way round). The mouse turns the view at once, between steps too.
- State in M5 (`app/in_game.h`): the application reads the game data from its first argument, `MM6R_DATA_PATH`, or its own folder when it lies in the game's (ADR-0017), and its own files from the folder `mm6r\` beside it, else the source tree's (`app::ownFiles`), and goes straight into the game (`--map=<file>` starts it on another map, for testing): `app::InGame` starts a new game (`rules::NewGame`, the party at the map's "Party Start"), runs `game::World::step` in fixed steps on the input of `app::Controls`, draws the current map with `render::MapView` from the party's eyes and builds a new view when the party goes to another map. The minimal HUD is the map's name from `MapStats.txt` in the debug font (`render::Renderer::text`) until the overlay UI (M7). Esc quits.
- Turn-based combat does not stop the loop — it changes the time advancement rules in `game`.

## Threads

- Main thread: SDL events, simulation, frame assembly.
- bgfx render thread (`bgfx::renderFrame` in a separate thread — bgfx's standard mode).
- Task pool (`std::jthread` × N) for asset loading and decompression. The simulation is single-threaded.

## Repository structure

```
CLAUDE.md
CMakeLists.txt  CMakePresets.json  conanfile.py  LICENSE (GPL-3.0)
conan/profiles/  conan/recipes/   Conan profiles and our own package recipes
apps/mm6r/                  game entry point
src/CMakeLists.txt         the only place where the C++ standard is declared
src/<module>/              include/mm6r/<module>/*.h + *.cpp
lang/en.json  lang/*.json  UI strings by key (en is the base)
tools/mm6tool/  tools/mm6viewer/  tools/totalcmd/
rules/mm6.json  rules/enhanced.json  rules/user/*.json
ui/layouts/*.json          overlay window markup
ui/mm6r.ini                 the [mm6r] section of mm6.ini as shipped (ADR-0017)
packaging/  scripts/package.py  the zip for players (release.md)
ui/mm6r.ini                 the [mm6r] section of mm6.ini as shipped (ADR-0017)
packaging/  scripts/package.py  the zip for players (release.md)
shaders/                   bgfx .sc shaders
tests/unit/  tests/data/ (synthetic fixtures)  tests/golden/
scripts/check_repository.py  hygiene check: no original data, no machine-specific paths
.github/workflows/         CI (ci.yml) and release verification (release.yml)
docs/en/  docs/ru/         documentation: English and Russian versions, adr/ in each
artpack/                   ← git submodule pointing to a separate art repository (optional)
```

## Configuration

The section `[mm6r]` of the game's `mm6.ini`, shared with the original (ADR-0017; `app::readSettings`): the window and the keys of the commands, each with its comment; added from `ui/mm6r.ini` on the first start. Volume, art pack path and UI language go there as they come. Command-line arguments override it.

## External dependencies

All dependencies come through Conan 2 (`conanfile.py`, ADR-0007). We do not put third-party library sources in the repository; if a package is not in ConanCenter, we write our own recipe in `conan/recipes/` that downloads the sources from a URL and verifies the hash.

| Library | Purpose | License |
| --- | --- | --- |
| SDL3 | window, input, platform | zlib |
| bgfx (+bx, bimg) | rendering on top of Vulkan/D3D12/Metal/GL | BSD-2 |
| glm | math | MIT |
| nlohmann/json | rules, manifests, markup | MIT |
| zlib | LOD decompression | zlib |
| fmt, spdlog | formatting, logs | MIT |
| doctest | tests | MIT |
| Dear ImGui | debug tools | MIT |
| cgltf | glTF 2.0 loading | MIT |
| stb_image | PNG/KTX previews | public domain |
| miniaudio | sound | MIT-0 |
| libsmacker | Smacker video | LGPL-2.1 (dynamic linking) |

All are compatible with GPL-3.0.
