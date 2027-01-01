# 09. Roadmap

Milestones are sequential; within a milestone tasks can be taken in any order unless there is an explicit dependency. Each milestone ends with **acceptance criteria** — a milestone is closed only when they are met and verified by tests or by the manual check described right here.

Notation: `[ ]` — not done, `[x]` — done. Document references are in parentheses.

---

## M0. Project skeleton

- [x] Repository: directory structure, `LICENSE` (GPL-3.0), `.gitignore` with the original formats (02)
- [x] CMake + presets `dev`/`release`/`ci`, `conanfile.py` with all dependencies; those missing from ConanCenter get our own recipes in `conan/recipes/` (02, ADR-0007)
- [x] C++ standard declared once in `src/CMakeLists.txt`; `/W4 /WX` and `-Wall -Wextra -Werror` on all targets (11)
- [x] Stub targets for all modules with correct dependencies
- [x] `core`: `Result<T>`, logging (spdlog), VFS, PRNG, base types (11)
- [x] `platform` + `render`: SDL3 window, bgfx init, clear screen with a color, exit on Esc
- [x] doctest, first unit test; `ctest` runs
- [x] GitHub Actions CI: Windows (MSVC), Linux (GCC + Clang), macOS (AppleClang); build + tests (10)
- [x] CI check "no original data" (01)
- [x] clang-format, clang-tidy, configs and a CI check (11)
- [x] CI check: no machine-specific paths in tracked files (11)
- [x] Tag-triggered release workflow following the `release.md` process (no packages yet — build and checks only)

**Acceptance:** on all three OSes the window opens with the Vulkan/D3D12/Metal backend; CI is green; a commit containing `test.lod` is blocked by the check.

## M1. Archives and inventory

- [x] `data::BinaryReader` with bounds checking (03)
- [x] `data::LodArchive`: header, directory, mmap, zlib (03)
- [x] `mm6tool list`, `mm6tool extract` (raw files) (07)
- [x] `data::TabTable` + synthetic fixtures (03)
- [x] `mm6tool inventory`: list of files in all LODs with types and sizes → JSON/CSV (07)
- [x] Refine `03-data-formats.md` against real data: file list, versions, discrepancies
- [x] Reference run of the original from the extracted data directory, without the installer: what it needs (registry keys, CD2 image, official patch) and running on Windows 11; steps in `reference-run.md` (golden values in M7 are taken from it)

**Acceptance:** `mm6tool inventory` on an MM6 installation lists all entries of the four LODs without errors; the report is attached to the PR (locally, not in git).

## M2. Images

- [x] Palettes, textures with mip levels → `core::Image` (03)
- [x] UI icons with transparency
- [x] Sprites + `dsft.bin` (frames, palettes, groups) (03)
- [x] `mm6tool extract --png` for textures, icons, sprites
- [x] `tools/mm6viewer`: texture and sprite browser with animation (ImGui)

**Acceptance:** all textures, icons and sprites decode (0 errors across the inventory); visual check of 20 random samples against the original game.

## M3. Indoor maps

- [x] BLV: vertices, faces, sectors, portals, BSP, lights, decorations, spawns (03)
- [x] DLV: initial state (03)
- [x] Sector meshes, face textures, animated textures (05)
- [x] Free camera in `mm6viewer`, portal culling, debug modes (05)
- [x] Decorations and monsters as billboards in starting poses

**Acceptance:** all `*.blv` load; the two dungeons of the starting area (Goblinwatch, Abandoned Temple) visually match the original in geometry and textures (comparison screenshots at their entrances).

**Accepted:** all 52 `*.blv` load; at both entrances the geometry, textures, decorations, entry position and view direction match the original. Known differences, planned: lighting (M4), monsters created at spawn points (M8).

## M4. Outdoor maps

- [x] ODM: terrain, tileset, BSP models, decorations, spawns (03)
- [x] Original lighting of indoor maps: sector darkness, light sources, darkening with distance (05; found missing in the M3 comparison)
- [x] Original lighting of outdoor maps (05)
- [x] DDM: initial state
- [x] Terrain rendering, tile transitions, water, sky (05); chunks and distance LOD moved to M10
- [x] Buildings and trees

**Acceptance:** all `*.odm` load; the starting map and two others visually match the original.

**Accepted:** all 15 `*.odm` load; New Sorpigal (the gate, the entrances of Goblinwatch and the Abandoned Temple), the Misty Islands pier and Castle Ironfist match the original in terrain, models, decorations and lighting, the camera placed at the party's position read from the original's saves. Known differences: the original's camera (horizon 16 of 344 pixels higher, far objects 10–13 % larger), the size and choice of the clouds, the draw distance (kept full by decision), weather (open-questions.md).

## M5. Party in the world

- [x] `game::World`, map loading, transitions between maps (08)
- [x] Party controller: movement, turning, gravity, jumping, falling (08)
- [x] Collisions with BLV and ODM, steps and slopes
- [x] Doors and moving faces
- [x] Fixed simulation step, interpolation in rendering (02)
- [x] `app`: "in game" state with a minimal HUD

**Acceptance:** you can walk through the starting town and one dungeon, open doors, move to a neighboring map and back.

## M6. Events, NPCs, houses

- [x] `EventVM`: opcodes across the corpus of all maps, tracing (08)
- [x] Triggers: click on a face/decoration, zones (faces stepped on), on loading the map (08)
- [x] Timers of events (SetTimer, OnLongTimer) over the game's clock (08, open-questions.md)
- [x] Chests and items on the ground (pickup; into a bag until the inventory and the chest window of M7, random items generated then)
- [x] Houses from `2devents.txt`: 2D screen, NPCs, topics, opening hours (temporary UI)
- [x] NPC dialogs, quest bits, auto notes (the variables of the party, topics and people changed by events, the first quest taken and turned in; news moved to M8, with the people of the streets)
- [x] Teleports between maps via events (MoveToMap; the dialog of entrances with the house screen of 06)
- [x] Stables and boats: destinations by weekday, the days on the road, the arrival points (08; the table of journeys of the exe in `rules/mm6.json`; the price and food with M7)

**Acceptance:** a test runs all EVT files: 0 unknown opcodes; the first quest of the starting town can be taken and turned in.

## M7. Characters, rules, interface

- [x] Inventory of the tables of the exe: the initialized data of `MM6.exe` (`.data`, 44 KB) mapped table by table, each found by a value known from the game, checked by at least one measurement in the original, its facts into `rules/mm6.json` and 03 (the house pictures and journeys of M6 are two of them)
- [x] `rules`: loader, merge patch, validation (by the readers, not a JSON Schema), hash (04)
- [x] `rules/mm6.json` with the real values of the original (04)
- [x] Characters: stats, skills, levels, conditions, `collectEffects` (04, 08)
- [x] Import of the party from an original save (`party.bin` of a `.mm6`): characters, skills, items; unknown fields kept (ADR-0010)
- [x] Items: tables, generation, properties, inventory grid, equipment (08)
- [x] UI framework: JSON layout, anchors, bindings, commands (06)
- [x] UI strings only via keys from `lang/en.json`; not a single UI string in code (06, ADR-0009)
- [x] Shops, teachers (with `canTrain`), training halls, guilds

**Acceptance:** a party is created, items are bought and equipped, skills and mastery up to Master are learned; the numbers in the character window match the original for a reference party (golden test, 10).

## M8. Combat, monsters, magic

- [x] Monsters: tables, spawning, states, sprite animations (08)
- [x] The people of the streets and the news they tell (`NPCNews.txt`, open-questions.md; done in M7 at the user's request, their voices wait for the sounds)
- [x] AI and pathfinding (outdoor, indoor)
- [x] Real-time and turn-based combat (08)
- [x] Projectiles, damage, death, loot, experience
- [x] All spells of the 9 schools by mastery (08)
- [x] Character conditions, death, resurrection at a temple

**Acceptance:** the first dungeon is cleared in both combat modes; every spell can be cast and has its effect (automated test over the spell list + manual check).

## M9. Full game in mm6 mode

- [x] Time, rest, food, day/night cycle, respawn and shop restocking (08)
- [x] The original's motion on slopes in the mm6 mode: thrown on along the slope where an ascent ends, hops on a descent (08; read from the exe, knob `followsSlopesDown`)
- [x] Travel (stables, ships), class promotion (08)
- [x] The end of the game and what of the story the exe does itself: the Hive, house exits, Archibald, the stables' vote, the Seer's lost items, Nicolai's escape, prison (08, `story` of `rules/mm6.json`)
- [x] The Arena (08)
- [x] Save/load and autosave in the original's format, loaded by the original too (08, ADR-0015; the Load window of the original's saves done in M8 at the user's request; the Save window, the autosave and the writing done; saves of mm6r loaded and played on in the original, 2026-12-13)
- [x] Full import of original saves: time, map states, NPCs; corpus test on saves from the reference run (ADR-0010; the corpus is the saves of the user's play of the original, `MM6R_SAVES_PATH`: each parsed, its map loaded, its party, shops, maps and picture brought in and written back unchanged; a save of ours stands the party where the original does, 1 above an indoor floor)
- [x] Sound, music, video clips (08; the music from the game folder's `Music`, as the GrayFace patch has it)
- [ ] Binaural sound for headphones (HRTF): a sound heard behind, above and below as it is (the user's request; a dependency or our own over an open HRTF set, its license checked first; 08)
- [x] Left from M8, small and mostly for the eye (coverage.md): the spell's picture over the portraits, the portrait animation of a monster's special attack, Armageddon's rocks, Meteor Shower and Starburst bouncing off monsters (all as the exe, 08)
- [x] Main menu, settings, key bindings (the title screens, the game menu, the settings window; the keys in `mm6.ini`, a window to bind them in M10; 06)
- [x] The settings in the section `[mm6r]` of the game's own `mm6.ini`, shared with the original, each with its comment, in place of `mm6r-display.json` and `ui/controls.json`; mm6r.exe in the game's folder, its own files in `mm6r\`, a zip for the beta (`scripts/package.py`) (ADR-0017)
- [ ] Playthrough of the whole game (console cheats allowed to speed it up) — the list of found discrepancies with the original is closed or entered in open-questions

**Acceptance:** the game can be completed from party creation to the final video on all three OSes, with original graphics. This is the **engine alpha**.

## M10. Graphics replacement: textures and interface

- [ ] `assets::Resolver`, manifest, pack priority (07)
- [ ] KTX2/Basis loading, PBR materials (05, 07)
- [ ] Modern pipeline: Forward+, lighting, shadows, sky, post-processing (05)
- [ ] Terrain in chunks with distance LOD and mask-based tile transitions (05)
- [ ] Smooth terrain: the outdoor ground without the corners of its grid (the concept below; 05, deviations)
- [ ] A setting of quality against speed, for weak graphics cards: the heavy effects lowered or left out each on its own (shadows: none, the sun's, the sun's and the fires'; water: flat or with waves; clouds: simple or with depth) and the world drawn at a lower resolution, stretched over the window; what costs most found first by the GPU time of each pass (F12); the user's AMD Radeon 610M, about 12 FPS outdoors as a player's GeForce GT 620, is the weak machine it is checked on (05, 06)
- [x] Smooth day and night: light changes without the original's jumps at 21:00 and 5:00, a sun moving across the sky by day with shadows of houses and trees following it, moon and stars at night; the time of day is seen in the world itself, so the day/night picture next to the minimap is no longer needed, and waiting does not cover the view with the rest dialog — time is seen passing (05, 06)
- [x] New sky and water: the sky drawn anew instead of the original's flat cloud texture (clouds with depth that move with the wind and colour with the hour), the sea and rivers with waves, reflections of the sky and shores, and foam at the coast (05)
- [ ] `mm6tool coverage`, `validate-pack`, `upscale` (07)
- [ ] Interface using art pack graphics, MSDF fonts, UI scale, blur under panels (06)
- [ ] First art pack: starting zone textures + the entire interface
- [ ] Main screen without the frame: party with spells on each, message line expanding into the log, minimap in a circle, hirelings, spells on the party, food and gold, a list of buttons, hints on pointing and on the right button; every element moved and set up by the player (06, ADR-0012)
- [ ] A window to bind the commands to keys and mouse buttons in the game (the settings in `mm6.ini` until then; 08)
- [ ] All overlay windows from the list in `06-ui-overlay.md` with original graphics

**Smooth terrain (a concept, the user's idea; to be settled before it is built).** The outdoor ground is drawn now as the map gives it, two triangles a cell of 512 units, so slopes and ridges break at the grid's lines, and a saddle cell (two opposite corners high, two low) becomes a ridge or a valley by the diagonal chosen. The ground is made finer at the map's load, about four times, its heights between the original's points taken from a bicubic Hermite spline through those points, its slopes limited so that nothing rises above or sinks below its neighbours: the original's heights stay exact, ridges and edges are rounded, a saddle becomes a true saddle. The tiles' textures lie on the new surface as they are, the normals smooth with it. Nothing is made beforehand and nothing of the original is kept: all of it is computed from the player's map. Indoors is not touched.

- Under and around buildings and decorations the smoothing fades to nothing, so that they stand on the original's heights; the coast is checked again (the water line, the foam, the shallows).
- Inside the game the party and everything on the ground walk on the smoothed surface, the one that is seen. With the original the game speaks in its own coordinates: a field of shifts (the smoothed height less the original's, nought at the grid's points) is added to a height wherever one comes in from the original (the map's monsters, people and items at the first visit, saves, events that move the party to a place, Lloyd's Beacon) and taken off wherever one goes out (saves, the beacon). The shift fades with the height above the ground, whole on it and nought some way up, so that the translation is exact both ways and the ones in the air are not moved. The rules of the original that read the ground (how steep a slope can be climbed) stay on the original's cells. This is a deviation from the exe, to be written in `deviations.md` with its decision.
- Tests: on made-up grids (a saddle, a ridge, a single peak, a step) the original's points do not move, nothing overshoots its neighbours, no breaks at the cells' edges; the translation there and back returns the same numbers; after a save nothing on the ground stands below the original's surface, saddles included; an original save loaded and saved again without a move keeps its positions.
- First an experiment behind a developer option, the picture alone, for the user to judge the shape (saddles shown as they were and as they become); then buildings, the coast, the walking and saves. Its place is beside the terrain's chunks and LOD above, which change the same mesh: about sixteen times as many triangles.

**Acceptance:** the starting zone has not a single original texture (`coverage` = 100% for its keys); 60 FPS @ 1440p on the reference machine.

## M11. 3D models

- [ ] glTF loading, skeletal animation, GPU skinning, instancing (05)
- [ ] Mapping monster states to clips (07)
- [ ] Collisions and hitboxes for models (radius from the manifest)
- [ ] 3D trees and decorations
- [ ] `mm6tool` reference sheets per monster: views and state frames (07, ADR-0011)
- [ ] `mm6viewer`: model next to the sprite at the same camera, direction and frame (ADR-0011)
- [ ] Monster models after their sprites in order of encounter frequency; NPCs and portraits

**Acceptance:** all monsters of the starting zone and the first dungeon are 3D, look like their sprites in the `mm6viewer` comparison, animations match states, combat works the same as with sprites.

## M12. Enhanced mode

- [ ] Decisions on the open questions from `04-rules-and-skills.md` (ADR)
- [ ] Features instead of one profile (ADR-0016): a layer of rules for each, loaded in any combination, the list of those picked in the save
- [ ] The Grandmaster and caps features: Grandmaster for all skills, caps for 6 class lines × 31 skills × 3 tiers
- [ ] Grandmaster effects in combat and magic
- [ ] Grandmaster teachers on maps (new NPCs or conditions)
- [ ] Mastery cap indicator in the skills window (06)
- [ ] The list of features at the start of a new game, saying that with any of them the saves are not for the original (06)
- [ ] A party of fewer than four, down to one (the user's request: today those who play alone have the others killed and never raised): its size picked as the party is created, the creation screen (06) and everything that counts on four remade: the portraits and windows, the sharing of experience, what monsters aim at, the scripts that name a character 1 to 4, "everyone" in halls and temples. One of the features of the list: the original's saves hold four (ADR-0016)
- [ ] Late-game balance; playthroughs with the features

**Acceptance:** the rules validator passes without errors; every reachable mastery level can be obtained; the game can be completed with each feature and with all of them.

## M13. Localization

- [ ] Interface language selection in settings; switching without restart (06)
- [ ] Russian translation of our own interface strings: `lang/ru.json` (06)
- [ ] Detecting the language of the player's copy; game texts come from its data (06, ADR-0009)
- [ ] Layout check: long strings, line wrapping, Cyrillic in all windows
- [ ] Test: every key from `lang/en.json` exists in every `lang/*.json`

**Acceptance:** all interface windows pass a manual check in English and Russian; the key completeness test is green.

## M14. Release 1.0

- [ ] Full art pack: all world textures, all monsters, the entire interface
- [ ] Performance: profiling, budgets from 05
- [ ] Installers/packages: Windows (zip + optionally MSI), Linux (AppImage), macOS (signed .app/.dmg — if possible); until then `scripts/build.sh` makes a `.tar.gz` and a zipped `mm6r.app` by hand (building.md)
- [ ] The music of a disc copy: the installer copies the audio tracks 2–16 of the second disc (a drive, or a `.bin/.cue` image) once into the game's `Music` as `2.mp3` … `16.mp3`, which the game already plays (08); mm6r itself reads no disc (the user's decision)
- [ ] One file, as the original with GrayFace's patch: our own data (`rules/`, `ui/`, `lang/`) built into the exe (byte arrays, as the shaders already are), the MSVC runtime static (`compiler.runtime=static`), (the game data found beside the exe put into the MM6 folder: done, ADR-0017); the large art of M10–M11 (HD textures, models) is a pack file beside it, as the original's `.lod` — decided when it comes (02, 07, release; a new ADR)
- [ ] ~~Everything the program writes goes into the user's own folder of the system~~ superseded by ADR-0017: the settings in the game's `mm6.ini`, the rest in `mm6r\` beside the program; the user's folder of the system only where the game's folder cannot be written (macOS, Linux packages). Whether the saves go there too is to decide: ADR-0015 has them in the original's `Saves`, in one list with its own
- [ ] First-run wizard: locating MM6 data, file verification (01)
- [ ] Player documentation (README, FAQ), project page
- [ ] Beta test, critical bug fixes
- [ ] The whole game played again from a save (the user's wish, put off): its start, the draw's seed and every input by step kept with it, the simulation at a fixed step with all chance from that seed; only the same build plays it back. The log of the actions (08) is there already
- [ ] Release following `release.md`

**Acceptance:** the success criteria from `00-vision.md` are met.
