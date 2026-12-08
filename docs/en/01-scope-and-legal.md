# 01. Scope and legal scheme

> This is not legal advice. The scheme follows the approach of OpenMW, OpenEnroth and similar projects.

## What comes from where

| Layer | Source | Included in the mm6r distribution |
| --- | --- | --- |
| Story, quests, dialogues, texts | Player's original data (`games.lod`, `icons.lod`) | No |
| Maps: geometry, placement, events | Player's original data | No |
| Item, monster, spell, NPC tables | Player's original data | No |
| Mechanics hardcoded in the exe (formulas, skill availability) | Read from the player's exe and checked by measurement (ADR-0013), described by us in `rules/mm6.json` as mechanics facts | Yes (without texts) |
| Mouse cursors (the target) | Read at start from the resources of the player's `MM6.exe` (ADR-0014) | No |
| UI window layout and contents | Reproduced by our code and markup | Yes |
| UI graphics | Our own | Yes (art pack) |
| World textures, 3D models, portraits, icons | Our own | Yes (art pack) |
| Sounds and music | Player's original data; replacement optional | No / our replacements — yes |
| Videos | Player's original data | No |
| Engine | Only our own code (GPL-3.0), no copying from other projects (ADR-0008) | Yes |
| Enhanced rules | Our own | Yes |

## Player requirements

Running requires an installed MM6 (disc or GOG). The reference version is English (ADR-0009); localized copies are supported as they are verified. The engine looks for data at the path from settings or the `--data` argument, checks that the required files are present and reports what is missing.

## Repository rules

- Original files and everything extracted from them go into `.gitignore`. CI checks that the repository contains no files with LOD (`LOD\0`) or Smacker (`SMK2`/`SMK4`) signatures or known names (`*.lod`, `*.snd`, `*.vid`).
- No strings from the game in the code. Map identifiers (`oute3`, `d01`) are allowed — they are file names.
- The art pack is a separate repository/archive with its own license (CC BY-SA 4.0 or as the artists choose).
- The project name and icon contain no trademarks.

## Risks

- Derivative images (our models of the same monsters, faithful to the sprites — ADR-0011) are a gray area; the owner accepts this risk. Risk mitigation: we don't sell, don't use trademarks, require the original.
- If the rights holder asks us to stop — the engine and rules remain, the art pack is taken down.
