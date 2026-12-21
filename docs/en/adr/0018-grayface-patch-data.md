# ADR-0018. GrayFace's patch data over the stock data

- **Status:** accepted (the user's decision)
- **Date:** 2026-12-21
- **Closes:** the open question of the reference data (`open-questions.md`)

## Context

Most players run the original with GrayFace's patch. Besides its changes to the program, the patch brings archives beside the stock ones in `data/`: `00 patch.games.lod` (26 maps), `00 patch.icons.lod` (the map scripts, `global.evt`, text tables such as `ITEMS.TXT`, `Quests.txt`, `npctext.txt`), `00 patch.sprites.lod` and `00 patch.bitmaps.lod`. Its `MM6Patch ReadMe.TXT` lists what they fix: the official 1.1 and 1.2 changes and its own. mm6r read only the stock archives, so it kept the stock data's bugs. One example is Silver Cove (`outd1`): two alike buildings both carry the door of house 406, and house 405 has no door, which the readme lists as "Duplicated house". In mm6r the second building led to the wrong house, and the book of the map lost its ring.

## Decision

- When the player's copy has the patch, mm6r reads the game's data from the patch's archives over the stock ones. Without the patch, it reads the stock data.
- `data::openGameArchive` opens `data/<name>.lod` and, when `data/00 patch.<name>.lod` lies beside it (any letter case), lays it over it (`LodArchive::overlay`). Each patch entry takes the place of the stock entry of the same name, ignoring case, or is added. The game opens `games.lod`, `icons.lod`, `bitmaps.lod` and `sprites.lod` this way. `00 add.icons.lod` (the patch's own pictures) is read as before.
- Data bugs the patch fixes are not fixed again in `rules/mm6.json`.

## Consequences

- The same mm6r plays a copy with the patch and one without slightly differently, as the original does with and without it.
- The tests on the original's data run on the developer's copy, which has the patch (`reference-run.md`). Tests that read one archive by its path (the format corpora) still read the stock archive.
- The changes the patch makes to the program itself (interface, controls, mechanics) are not data and do not come with this decision: each one stays a matter of `deviations.md`.
