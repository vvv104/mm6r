# 03. MM6 data formats

> **Status:** description based on known community materials. Before implementation, each structure is cross-checked against open format descriptions (OpenEnroth — MM6 formats are close to MM7, differing in structure versions; the MMArchive utility (GrayFace); the `mmarch` package) and verified on real data. These projects are a source of knowledge only: we do not copy their code (ADR-0008). Discrepancies found are recorded right here.
> All fields are little-endian. Structures are read through an explicit parser (`BinaryReader`), **not** via `reinterpret_cast` of packed structs.

## Installation files

| File | Contents |
| --- | --- |
| `data/bitmaps.lod` | World textures (8-bit with palette), palettes |
| `data/sprites.lod` | Sprites: monsters, NPCs, trees, decorations, items on the ground |
| `data/icons.lod` | UI, portraits, item and spell icons, text tables (`*.txt`), binary tables (`d*.bin`) |
| `data/games.lod` | Maps: `*.odm`, `*.blv`, deltas `*.ddm`/`*.dlv`, scripts `*.evt`, strings `*.str` |
| `data/new.lod` | (if present) — **verify** |
| `sounds/audio.snd` | Sounds (WAV, some zlib-compressed) |
| `anims/*.vid` | Containers with Smacker videos |
| `music/*.mp3` or CD audio | Music (in the disc version — CD tracks; see open-questions) |

## LOD

An archive with a flat directory.

- Header: signature `LOD\0`, version (`GameMM6`/`MMVI` — **verify the exact string**), description, sizes.
- Directory: name (16 bytes, ASCIIZ), offset, size, service fields.
- Entry contents depend on the archive: texture (header + palette + mip levels), sprite (header + RLE lines), "raw" file with a zlib header (packed/unpacked size) for tables and maps.

Implementation: `data::LodArchive` — opens the file, reads the directory, returns `std::span<const std::byte>` via mmap; decompression is lazy and cached.

## Textures (`bitmaps.lod`, `icons.lod`)

- Header: name, dimensions, data size, flags, palette id, zlib data size.
- Pixels are 8-bit indices; world textures have 4 mip levels (sizes /1, /2, /4, /8).
- 256×RGB palette: embedded or by id from `pal*.` in `bitmaps.lod`.
- Transparency: index 0 in UI icons is transparent (**verify** for each category).

Output: `core::Image` RGBA8.

## Sprites (`sprites.lod`)

- Header: name, dimensions, palette, data size; line table (start/end of the opaque span, offset).
- The palette is set by the frame table (`dsft.bin`), not by the sprite itself.
- A monster = a set of frames for 8 directions × states (standing, walking, attacking, taking damage, dying, dead).

Descriptor tables (in `icons.lod`): `dsft.bin` (sprite frames), `dtft.bin` (animated textures), `dift.bin` (icon animations), `dpft.bin` (portrait animations), `dmonlist.bin` (monsters: sprites, sizes, sounds), `dobjlist.bin` (objects/projectiles), `ddeclist.bin` (decorations), `dchest.bin` (chests), `doverlay.bin`, `dsounds.bin`.

For 3D replacement a stable key is needed: `monster + state + direction` → `assets` maps it to a model and an animation clip (see `07-asset-pipeline.md`).

## Outdoor maps: ODM + DDM

- `*.odm` — static part: name, 128×128 terrain (height map, tile map, attributes), tile set, BSP models (buildings) with faces and textures, decorations, spawns, event faces.
- `*.ddm` — mutable state: map exploration, face and decoration state, monsters, items on the ground, chests, map variables.
- Terrain cell height is a multiplier (32 in MM7, **verify** for MM6), cell size is 512 units.

## Indoor maps: BLV + DLV

- `*.blv` — portal geometry: vertices, faces (polygons with plane, texture, flags), sectors, portals between sectors, BSP nodes, doors, light sources, decorations, spawns.
- `*.dlv` — mutable state: doors, faces, monsters, items, chests, variables.

## Events: EVT + STR

- `*.evt` — map script bytecode: records of the form `(eventId, step, opcode, args…)`. Triggers — click on a face/decoration, entering a zone, timer, conversation.
- `*.str` — strings referenced by events.
- Global events: `global.evt` / `global.str` in `icons.lod` (**verify**).
- The MM6 opcode set is a subset of MM7's, with partially different numbers. The opcode table is maintained in `src/data/evt_opcodes_mm6.inc` with a "verified / not verified" mark.

## Text tables (`icons.lod`)

TAB-separated tables, the first lines are headers. Examples: `items.txt`, `stditems.txt`, `spcitems.txt`, `spells.txt`, `monsters.txt`, `npcdata.txt`, `npcnews.txt`, `npctopic.txt`, `npctext.txt`, `2devents.txt` (houses/shops/guilds), `quests.txt`, `skilldes.txt`, `class.txt`, `stats.txt`, `trans.txt`, `hostile.txt`, `potion.txt`, `mapstats.txt`, `scroll.txt`, `merchant.txt`. **Verify** the list and columns against real data by running `m6tool inventory`.

Parser: `data::TabTable` (rows, columns, typed access with checks); specific tables are separate classes with unit tests on synthetic fixtures.

## Original saves

The `.mm6` format is a LOD-like archive with the party state and map deltas. Import support is an optional task (M9+).

## Implementation order

1. LOD + zlib + directory → `m6tool list/extract`.
2. Palettes and textures → PNG dump (locally, not in git).
3. Text tables → JSON dump for debugging.
4. Sprites and `dsft.bin`.
5. BLV/DLV → indoor rendering.
6. ODM/DDM → outdoor rendering.
7. EVT/STR → interpreter.
