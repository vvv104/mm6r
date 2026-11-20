# 03. MM6 data formats

> **Status:** description based on known community materials. Before implementation, each structure is cross-checked against open format descriptions (OpenEnroth — MM6 formats are close to MM7, differing in structure versions; the MMArchive utility (GrayFace); the `mmarch` package) and verified on real data. These projects are a source of knowledge only: we do not copy their code (ADR-0008). Discrepancies found are recorded right here.
> All fields are little-endian. Structures are read through an explicit parser (`BinaryReader`), **not** via `reinterpret_cast` of packed structs.

## Installation files

| File | Contents |
| --- | --- |
| `data/bitmaps.lod` | World textures (8-bit with palette), palettes `pal*` |
| `data/sprites.lod` | Sprites: monsters, NPCs, trees, decorations, items on the ground (`spriteLO.lod` — the low-detail install option) |
| `data/icons.lod` | UI, portraits, item and spell icons, palettes, text tables (`*.txt`), binary tables (`d*.bin`), map scripts `*.evt` and their strings `*.str`, bitmap fonts `*.fnt`, full-screen pictures `*.pcx` |
| `data/games.lod` | Maps: `*.odm`, `*.blv` and their initial state `*.ddm`/`*.dlv` |
| `data/new.lod` | Not part of the installation: the game creates it when a game starts and keeps the current state there (directory `chapter`: map states `*.dlv`/`*.ddm` of visited maps, `party.bin`, `clock.bin`, `header.bin`, `npcdata.bin`, `overlay.bin`, `image.pcx`) |
| `data/00 *.lod` | Optional archives of the GrayFace patch, loaded over the stock ones (`reference-run.md`) |
| `sounds/audio.snd` | Sounds (WAV, some zlib-compressed) |
| `anims/*.vid` | Containers with Smacker videos |
| `music/*.mp3` or CD audio | Music (in the disc version — CD tracks; see open-questions) |

## LOD

An archive of one or more directories, each a flat list of entries. Verified on the MM6 archives (M1); the byte layout is in `src/data/include/mm6r/data/lod_archive.h`.

- Header (256 bytes): signature `LOD\0`, version (`MMVI`; `GameMMVI` in `games.lod`), description (for example "Icons for MMVI."), unknown u32 = 100, directory count. The rest of the header holds uninitialised bytes.
- Directory record (32 bytes, from offset 0x100): name, offset, size, entry count. Every MM6 archive has exactly one directory (`icons`, `bitmaps`, `sprites08`, `maps`; `chapter` in `new.lod`).
- Entry record (32 bytes): name (16 bytes, ASCIIZ), offset relative to the directory, size. Every entry lies inside its directory. Names are not guaranteed to be unique: `new.lod` written by the game holds `header.bin` twice (the second copy is zero-filled); a lookup by name returns the first entry.
- Entry contents depend on the archive:
  - `games.lod`: u32 packed size, u32 unpacked size, zlib stream (all 134 entries). Map states in `new.lod` use the same container; its other entries are stored raw.
  - `icons.lod`, `bitmaps.lod`: a 48-byte header (name, pixel size, data size, image fields, unpacked size at +40, flags at +44); unpacked size 0 means the data is stored as is. Files (tables, `.bin`) have pixel size 0 and entry size = 48 + data size; images also carry a 768-byte palette after the data.
  - `sprites.lod`: sprite format (header + RLE lines).

Implementation: `data::LodArchive` maps the file into memory (`core::MappedFile`), reads the directories and returns entry bytes as `std::span<const std::byte>`; decompression is done by the callers.

## Textures (`bitmaps.lod`, `icons.lod`)

Verified on all images (M2); the byte layout is in `src/data/include/mm6r/data/lod_image.h`.

- Header (48 bytes): name, pixel size (= width × height), data size, width, height, log2 of both (textures), two unknown u16 (width − 1 and height − 1 for textures), palette id, unpacked size, flags.
- Pixels are 8-bit indices of every mip level, level 0 first, then levels of half the size; zlib-packed when the unpacked size is set. The 1692 world textures of `bitmaps.lod` are power-of-two sized and have 4 levels (/1, /2, /4, /8); the 2467 images of `icons.lod` have 1 level and any size.
- Palette: 256 × RGB, 8 bits per channel, stored right after the pixels of every image. Textures also name a palette by id; the embedded palette always equals `pal<id>` of `bitmaps.lod`. Palette entries `pal*` (266 in `bitmaps.lod`, 3 in `icons.lod`) are an empty header followed by the 768 bytes.
- Flags: textures 0x12/0x13; icons 0x0, 0x10, 0x200, 0x210. Flag 0x200 marks a colour key: palette index 0 is transparent (573 icons — items, spell icons; index 0 is cyan or magenta in their palettes; checked visually). Icons without it are opaque. The meaning of 0x10 and of the texture flags, and transparency of world textures, are **verify** in M3.

Output: `data::LodImage` (indices per level and palette) and `core::Image` RGBA8 via `data::toImage`.

## Sprites (`sprites.lod`)

- Verified on all 4314 sprites (M2); the byte layout is in `src/data/include/mm6r/data/lod_sprite.h`. Header (32 bytes): name, data size, width, height, palette id, three unknown u16, unpacked size; then one 8-byte line record per row (begin, end inclusive, offset into the pixels; begin −1 marks an empty row); then the pixels, zlib-packed.
- The sprite has no palette of its own: its palette id names `pal<id>` in `bitmaps.lod` (66 distinct ids, all present). The palette that counts is the one of the frame in `dsft.bin`: the same sprites are recoloured per monster variant (goblin frames use palette 225, the `gbb…` variant 226).
- Frame table `dsft.bin` (icons.lod; verified on all 6455 frames and 1656 groups, layout in `src/data/include/mm6r/data/sprite_frames.h`): u32 frame count, u32 group count, 56-byte frame records (group name on the first frame, sprite name, run-time ids, scale 16.16, flags, glow radius, palette id, frame time, group total time on the first frame), then u16 indices of the first frame of every group sorted by group name ignoring case. Flags: 0x4 first frame of a group, 0x1 more frames follow, 0x10 one image for all directions. Otherwise a frame has views `<sprite>0` (front) … `<sprite>4` (back); directions 5–7 reuse images 3–1 mirrored when flag `1 << (8 + direction)` is set (0x2000/0x4000/0x8000). The total time of every group equals the sum of its frame times; a frame with time 0 is never shown (`data::frameAt`), the unit of time is open. Five group names repeat (e.g. `light07`, `3claw`). 65 sprite names referenced by frames are absent from `sprites.lod` (e.g. arrow views 1–3, `3gem7`, `NULL`) — see `open-questions.md`.
- Transparency: pixels outside the row spans, and index 0 inside them (the cyan colour key around the figure), are transparent (checked visually).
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

`icons.lod` of MM6 holds 30 tables (verified in M1): `2DEvents.txt` (houses/shops/guilds), `Autonote.txt`, `Autonotes.txt`, `Awards.txt`, `Class.txt`, `errorlog.txt`, `GLOBAL.TXT`, `ITEMS.TXT`, `MapStats.txt`, `Merchant.txt`, `MONSTERS.TXT`, `npcbtb.txt`, `NPCdata.txt`, `npcnames.txt`, `NPCNews.txt`, `npcprof.txt`, `npctext.txt`, `npctopic.txt`, `passwords.txt`, `PROFTEXT.txt`, `Quests.txt`, `RNDITEMS.TXT`, `Scroll.txt`, `SKILLDES.TXT`, `SPCITEMS.TXT`, `Spells.txt`, `stats.txt`, `STDITEMS.TXT`, `Trans.txt`, `USEITEMS.TXT`. There is no `hostile.txt` or `potion.txt` in MM6. Columns are verified table by table when each table gets its class.

Format (verified on all 30): Excel "Text (Tab delimited)" export. Records end with CRLF, fields are separated by tabs, the first 1–3 rows are headers. A field that starts with a quote is quoted: it may contain tabs and line breaks (a bare LF inside a field; multi-line texts in `npctext.txt`, `PROFTEXT.txt`, `Scroll.txt`), and a doubled quote stands for one quote. Text is in Windows-1252 (curly quotes, dashes, ellipsis: bytes 0x85, 0x91–0x97).

Parser: `data::TabTable` splits a table into rows and cells and keeps the original bytes; it does not interpret headers or convert the encoding. Specific tables are separate classes with typed access and unit tests on synthetic fixtures.

## Original saves

A `.mm6` save is a LOD archive with directory `chapter`, the same layout as `new.lod`: `party.bin`, `clock.bin`, `header.bin`, `npcdata.bin`, `overlay.bin`, the states of visited maps (`*.dlv`, `*.ddm`, packed like in `games.lod`) and `image.pcx`. Importing them is a goal (ADR-0010): the party in M7, the rest in M9. Parsers keep the fields they do not interpret, so that export stays possible.

## Implementation order

1. LOD + zlib + directory → `mm6tool list/extract`.
2. Palettes and textures → PNG dump (locally, not in git).
3. Text tables → JSON dump for debugging.
4. Sprites and `dsft.bin`.
5. BLV/DLV → indoor rendering.
6. ODM/DDM → outdoor rendering.
7. EVT/STR → interpreter.
