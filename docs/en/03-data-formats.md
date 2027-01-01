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
| `data/00 *.lod` | Optional archives of the GrayFace patch: `00 patch.<name>.lod` is laid over `<name>.lod` when present (ADR-0018) |
| `sounds/audio.snd` | Sounds (`data::SndArchive`, M9): u32 count, then 52-byte entries, char[40] name, u32 offset, u32 stored size, u32 size of the WAV file; where the sizes differ the data is a zlib stream. The sounds are named in `dsounds.bin` (icons.lod, `data::SoundTable`): u32 count, 112-byte records, char[32] the name in audio.snd, u32 the number the game plays it by, u32 its type, u32 flags, the rest filled at run time |
| `anims/*.vid` | Containers with Smacker videos (`data::VidArchive`, M6): u32 count, then 44-byte entries, char[40] name (without extension) and u32 offset; a video runs to the next offset; `assets::SmackerVideo` decodes one frame by frame with libsmacker, and its sound whole apart, the first audio track as a WAV file (`SmackerVideo::sound`; the interior of the stables: 460×344, 20 frames of 0.1 s, looped). Anims1.vid holds 40 (house interiors: `Stables`, `Ship`, `BlcksMid`...), Anims2.vid 87 (more interiors, dungeon entrances `d01`..., cut scenes) |
| `music/*.mp3` or CD audio | Music (in the disc version — CD tracks; see open-questions) |
| `MM6.exe` | The game reads the arrow and spell target at startup ("Cursors of the exe", ADR-0014) |

## LOD

An archive of one or more directories, each a flat list of entries. Verified on the MM6 archives (M1); the byte layout is in `src/data/include/mm6r/data/lod_archive.h`.

- Header (256 bytes): signature `LOD\0`, version (`MMVI`; `GameMMVI` in `games.lod`), description (for example "Icons for MMVI."), unknown u32 = 100, directory count. The rest of the header holds uninitialised bytes.
- Directory record (32 bytes, from offset 0x100): name, offset, size, entry count. Every MM6 archive has exactly one directory (`icons`, `bitmaps`, `sprites08`, `maps`; `chapter` in `new.lod`).
- Entry record (32 bytes): name (16 bytes, ASCIIZ), offset relative to the directory, size. Every entry lies inside its directory. Names are not guaranteed to be unique: `new.lod` written by the game holds `header.bin` twice (the second copy is zero-filled); a lookup by name returns the first entry.
- Entry contents depend on the archive:
  - `games.lod`: u32 packed size, u32 unpacked size, zlib stream (all 134 entries). Map states in `new.lod` use the same container; its other entries are stored raw. In a save, a map state the game wrote itself has the size of the whole entry, these 8 bytes with it, in place of the packed size (those copied from `games.lod` keep the packed size; seen on saves, M7); both are read.
  - `icons.lod`, `bitmaps.lod`: a 48-byte header (name, pixel size, data size, image fields, unpacked size at +40, flags at +44); unpacked size 0 means the data is stored as is. Files (tables, `.bin`) have pixel size 0 and entry size = 48 + data size; images also carry a 768-byte palette after the data.
  - `sprites.lod`: sprite format (header + RLE lines).

Implementation: `data::LodArchive` maps the file into memory (`core::MappedFile`), reads the directories and returns entry bytes as `std::span<const std::byte>`; decompression is done by the callers.

## Textures (`bitmaps.lod`, `icons.lod`)

Verified on all images (M2); the byte layout is in `src/data/include/mm6r/data/lod_image.h`.

- Header (48 bytes): name, pixel size (= width × height), data size, width, height, log2 of both (textures), two unknown u16 (width − 1 and height − 1 for textures), palette id, unpacked size, flags.
- Pixels are 8-bit indices of every mip level, level 0 first, then levels of half the size; zlib-packed when the unpacked size is set. The 1692 world textures of `bitmaps.lod` are power-of-two sized and have 4 levels (/1, /2, /4, /8); the 2467 images of `icons.lod` have 1 level and any size.
- Palette: 256 × RGB, 8 bits per channel, stored right after the pixels of every image. Textures also name a palette by id; the embedded palette always equals `pal<id>` of `bitmaps.lod`. Palette entries `pal*` (266 in `bitmaps.lod`, 3 in `icons.lod`) are an empty header followed by the 768 bytes.
- Flags: textures 0x12/0x13; icons 0x0, 0x10, 0x200, 0x210. Flag 0x200 marks a colour key: palette index 0 is transparent (573 icons — items, spell icons; index 0 is cyan or magenta in their palettes; checked visually). Icons without it are opaque. When decoded, a transparent pixel takes the colour of the picture round it (`core::bleedIntoTransparent`), so that smoothing shows no key colour at the edges. The meaning of 0x10 and of the texture flags, and transparency of world textures, are **verify** in M3.

Output: `data::LodImage` (indices per level and palette) and `core::Image` RGBA8 via `data::toImage`.

## Sprites (`sprites.lod`)

- Verified on all 4314 sprites (M2); the byte layout is in `src/data/include/mm6r/data/lod_sprite.h`. Header (32 bytes): name, data size, width, height, palette id, three unknown u16, unpacked size; then one 8-byte line record per row (begin, end inclusive, offset into the pixels; begin −1 marks an empty row); then the pixels, zlib-packed.
- The sprite has no palette of its own: its palette id names `pal<id>` in `bitmaps.lod` (66 distinct ids, all present). The palette that counts is the one of the frame in `dsft.bin`: the same sprites are recoloured per monster variant (goblin frames use palette 225, the `gbb…` variant 226).
- Frame table `dsft.bin` (icons.lod; verified on all 6455 frames and 1656 groups, layout in `src/data/include/mm6r/data/sprite_frames.h`): u32 frame count, u32 group count, 56-byte frame records (group name on the first frame, sprite name, run-time ids, scale 16.16, flags, glow radius, palette id, frame time, group total time on the first frame), then u16 indices of the first frame of every group sorted by group name ignoring case. Flags: 0x4 first frame of a group, 0x1 more frames follow, 0x10 one image for all directions. Otherwise a frame has views `<sprite>0` (front) … `<sprite>4` (back); directions 5–7 reuse images 3–1 mirrored when flag `1 << (8 + direction)` is set (0x2000/0x4000/0x8000). The total time of every group equals the sum of its frame times; a frame with time 0 is never shown (`data::frameAt`), the unit of time is open. Five group names repeat (e.g. `light07`, `3claw`). 65 sprite names referenced by frames are absent from `sprites.lod` (e.g. arrow views 1–3, `3gem7`, `NULL`) — see `open-questions.md`.
- Transparency: pixels outside the row spans, and index 0 inside them (the cyan colour key around the figure), are transparent (checked visually).
- A monster = a set of frames for 8 directions × states (standing, walking, attacking, taking damage, dying, dead).

Descriptor tables (in `icons.lod`): `dsft.bin` (sprite frames), `dtft.bin` (animated textures), `dift.bin` (icon animations), `dpft.bin` (portrait animations), `dmonlist.bin` (monsters: sprites, sizes, sounds), `dobjlist.bin` (objects/projectiles), `ddeclist.bin` (decorations), `dchest.bin` (chests), `doverlay.bin`, `dsounds.bin`.

Object kinds `dobjlist.bin` (`data::ObjectList`, M6; 232 records, layout in `src/data/include/mm6r/data/object_lists.h`): u32 count, 52-byte records: name (32 bytes), u16 id, radius, height, flags, the dsft.bin frame that starts its sprite group, its lifetime in ticks (768 for missiles; a burst's is how long it stands), 2 bytes, its speed when launched (units a second: 6000 for monsters' missiles, 4000 for most spells), 4 bytes not decoded. Maps and the "Sprite Index" of `ITEMS.TXT` name a kind by its id, which is not its position (the record of id 126 is the 105th).

Animated texture table `dtft.bin` (icons.lod; verified on all 19 frames, layout in `src/data/include/mm6r/data/texture_frames.h`): u32 frame count, then 20-byte frame records (texture name, run-time texture id, frame time, total time of the animation on its first frame, flags). Flags: 0x2 first frame of an animation, 0x1 more frames follow. An animation is named by the texture of its first frame; its total time equals the sum of its frame times; the time unit is taken to be that of `dsft.bin` (open). Of the 4 animations the first is a single `null` frame and one names textures absent from `bitmaps.lod`. No face of any `*.blv` starts with an animated texture: animations appear when an event sets a face texture to the first frame of one (seen in `d12.evt` and `d17.evt`).

Animated icon table `dift.bin` (icons.lod; verified on all 61 frames, layout in `src/data/include/mm6r/data/icon_frames.h`): u32 frame count, then 32-byte frame records (group name on the first frame of a group, icon name, frame time, total time of the group on its first frame, flags, run-time icon id). Flags: 0x4 first frame of a group, 0x1 more frames follow. Its groups are `glow01` to `glow05` (6 frames each: the glimmers of the panel; the exe glimmers the food with `glow03` and the gold with `glow05`) and `fire`; the exe counts their times eight ticks of 1/128 s to a unit.

Decoration table `ddeclist.bin` (icons.lod; 230 records, layout in `src/data/include/mm6r/data/object_lists.h`): u32 count, 80-byte records: name (32 bytes; maps place decorations by it, ignoring case), description (32 bytes), i16 (always 0), u16 height, u16 radius, i16 light radius, u16 sprite — the index in `dsft.bin` of the first frame of its group (true for all 230), u16 flags, i16 sound id, u16. Flag 0x20 marks a place that is not drawn (only the party start has it); torches have 0x8, meaning open. 5761 of the 5776 decorations placed in maps find their record; the rest have names absent from the table (`Flour Sack`, `Flambeaux`, `cndlabr0`, `Cactus14`).

Monster table `dmonlist.bin` (icons.lod; 173 records, same header): 148-byte records: u16 height, u16 radius, u16 speed, i16 (always 0), 4 × u16 sound ids, internal name (32 bytes), 10 sprite groups of `dsft.bin` (10 bytes each) by pose: standing, walking, melee attack, ranged attack, hit, dying, dead, fidget; the last two are always empty. Every group exists in `dsft.bin` except the dead pose of two sea serpent kinds.

For 3D replacement a stable key is needed: `monster + state + direction` → `assets` maps it to a model and an animation clip (see `07-asset-pipeline.md`).

## Outdoor maps: ODM + DDM

- `*.odm` — static part: name, 128×128 terrain (height map, tile map, attributes), tile set, BSP models (buildings) with faces and textures, decorations, spawns, event faces.
- `*.ddm` — mutable state: map exploration, face and decoration state, monsters, items on the ground, chests, map variables.
- Terrain: map z = height × 32 (verified: on all 580 models standing on non-zero ground, the model bottom is the height of its cell × 32), cell size 512 units, the map centre at x = y = 0, row 0 at the north edge (+y), column 0 at the west edge (−x).

ODM layout, verified on all 15 `*.odm` of `games.lod` (M4; every file consumed to its last byte; byte layout in `src/data/include/mm6r/data/odm.h`):

| Part | Contents |
| --- | --- |
| Header, 176 bytes | name, file name, version (`MM6 Outdoor v1.11`), sky texture, tile set (32 bytes each), 4 × (u16 tile group, u16 first tile) |
| Terrain | 128 × 128 u8 heights, 128 × 128 u8 tiles, 128 × 128 u8 attributes, row by row from the north |
| Models | u32 count, 188-byte headers (two names, counts of vertices, faces and BSP nodes, position, bounding data); then per model: vertices (3 × i32), faces (308 bytes), u16 per face (run time), BSP nodes (none in MM6), 10-byte texture name per face |
| Model face, 308 bytes | plane (16.16), floor height coefficients, u32 attributes, 20 vertex ids and 20 each of texture u, v and x, y, z displacements (up to 20 vertices; with fewer the next entry repeats the first), texture delta u/v, bounding box, cog number, event id, cog trigger, vertex count, polygon type. Faces with fewer than 3 vertices and faces without a texture exist |
| Decorations | as in `*.blv` |
| Face id grid | u32 count, u16 face ids; then 128 × 128 u32, per cell the index of its first face id (probably the model faces over the cell, for collisions; checked in M5) |
| Spawn points | as in `*.blv` |

DDM layout of the initial state, verified on all 15 `*.ddm` (M4; byte layout in `src/data/include/mm6r/data/ddm.h`): a 1944-byte header, zero in every initial state; in a save what the party has seen of the map (verified on saves, M7: 8 bytes as in a DLV, then two grids of 88 x 88 bits, rows from the north, the cells of a row from the west, the first of each eight in a byte's high bit — the cells seen fully, then the cells seen at all; `data::ddmExploration`), then monsters, objects and chests exactly as in `*.dlv`, 200 bytes of event variables and 56 bytes of time; there are no doors. Every map has 20 chests; 266 monsters are placed in all outdoor maps (38 in New Sorpigal), all of existing kinds.

Terrain tiles `dtile.bin` (icons.lod; 882 records, layout in `src/data/include/mm6r/data/tile_table.h`): u32 count, 26-byte records: texture name (16 bytes; bitmaps.lod; empty for unused entries), two run-time u16, u16 tile set, u16 section, u16 attributes (2 on water, 512 on roads). A cell's tile value below 90 is the index itself; from 90 on, every 36 values form a group whose first tile is in the ODM header (`tileGroups`; the fourth group, roads, runs on to 255) — this leads every cell of the 15 maps to an existing texture (`data::terrainTileIndex`). Transitions between tile sets are tiles of their own (`grdrtNE`…), so the terrain needs no blending. 146 names of the table are absent from bitmaps.lod (tile sets MM6 does not use).

Totals: 921 models, 37 187 faces. The starting area New Sorpigal is `oute3.odm` (sky `plansky2`, tile set `grastyl`, 85 models, 478 decorations, 56 spawn points).

## Indoor maps: BLV + DLV

- `*.blv` — portal geometry: vertices, faces (polygons with plane, texture, flags), sectors, portals between sectors, BSP nodes, doors, light sources, decorations, spawns.
- `*.dlv` — mutable state: doors, faces, monsters, items, chests, variables.

BLV layout, verified on all 52 `*.blv` of `games.lod` (M3; every file is consumed to its last byte; byte layout in `src/data/include/mm6r/data/blv.h`). The entry is packed like every `games.lod` entry; the layout below is the unpacked data.

| Part | Contents |
| --- | --- |
| Header, 136 bytes | 104 bytes of text (unused), then u32 sizes of the face data, the sector data, the sector light data and the door data (in `*.dlv`), 16 bytes of zeros |
| Vertices | u32 count, 3 × i16 each |
| Faces | u32 count, 80 bytes each: plane (normal and distance, 16.16 fixed point), 3 × i32 floor height coefficients, u32 attributes, 6 run-time pointers, u16 face extra, u16 bitmap (run time), u16 sector, i16 back sector, bounding box (6 × i16), u8 polygon type, u8 vertex count, 2 bytes padding. MM7 faces have 16 more bytes: a float copy of the plane |
| Face data | per face 6 arrays of `vertex count + 1` i16: vertex ids, x, y, z displacements, texture u, texture v; the last vertex repeats the first. Two faces (`d18`, `d19`) have 0 vertices and a garbage id |
| Face textures | 10-byte name per face (bitmaps.lod) |
| Face extras | u32 count, 36 bytes each (face id at +12, texture delta u, v at +20, +22, event id at +26, the rest not interpreted), then a 10-byte name per extra (mostly empty) |
| Sectors | u32 count, 116 bytes each: u32 flags, 11 lists (u16 count, padding, run-time pointer): floors, walls, ceilings, fluids, portals, faces (the padding holds the count of non-BSP faces), cylinder faces, cogs, decorations, markers, lights; then 3 × i16 (not interpreted; observed -30000, 0, 0), i16 darkness 0–31 (7–31 observed; the lighting, see 05), 2 × i16 (BSP node, 0) and the bounding box |
| Sector data | u16 ids of the 9 lists floors…markers of every sector (cylinder faces are not stored); then the light ids of every sector |
| Doors | u32 count only (the doors are in `*.dlv`) |
| Decorations | u32 count, 28 bytes each: u16 description id (0 in the file; the name selects the description), u16 flags, 3 × i32 position, i32 rotation, 4 × u16 of which the second (+22) is the event clicking the decoration runs (40 of 45 non-zero values in a sample of 12 maps are events of the map's script; M6) and the fourth (+26) the direction in degrees, which counts while the rotation is 0 (read from the exe for the Party Start), the rest not interpreted; then a 32-byte name per decoration (`ddeclist.bin`) |
| Lights | u32 count, 12 bytes each: 3 × i16 position, i16 (0; 8 in four maps), i16 brightness (31; -31 once, in `d10`), i16 radius (8–768) |
| BSP | u32 count, 8 bytes each: i16 front, back, first coplanar face, coplanar face count |
| Spawns | u32 count, 20 bytes each: 3 × i32 position, u16 radius, kind, index, attributes |
| Outlines (map) | u32 count, 12 bytes each: u16 vertex 1, 2, face 1, 2, i16 z, u16 flags (bit 0: seen, set by the exe at run time) |

Polygon types: 1 wall, 3 floor, 4 sloped floor, 5 ceiling, 6 sloped ceiling. Attribute 0x1 marks a portal (every face listed as a sector portal has it); other attribute bits are decoded as their effects are implemented. Of the faces with an event (in a sample of 8 indoor and 4 outdoor maps, M6), 1 273 of 1 338 have 0x02000000, which only 18 faces without one have: clicking the face runs its event (`BlvFace::kClickable`, `OdmFace::kClickable`); 58 have 0x04000000, taken as running the event when the party steps on the face (`kSteppedOn`).

DLV layout of the initial state, verified on all 52 `*.dlv` of `games.lod` (M3; every file consumed to its last byte together with its BLV; byte layout in `src/data/include/mm6r/data/dlv.h`):

| Part | Contents |
| --- | --- |
| Header, 883 bytes | all zero in the initial states; in a save u32 how many times the map was made anew and u32 the day it last was, the first day 1 (`mapMadeOn`, verified on saves, M8; both 0 for a map not visited), then 875 bytes of bits, the high bit first: which outlines of the BLV the party has seen (read from the exe, M8: `dlvSeenOutlines`) |
| Monsters | u32 count, 548 bytes each: name (32 bytes), u8 monster kind at 0x34 (1-based id in `dmonlist.bin`), its numbers from 0x35 (M8; read from the exe, whose copy of a row of MONSTERS.TXT they are; codes in `monsterRecord` of `rules/mm6.json`): u8 level, treasure chance, gold dice and sides, item level, item kind, flies, move, AI type, hostility (0x3E), preference bits, bonus (0x40) and its times, first attack (type, dice, sides, bonus, missile), second attack's chance (0x47) and the same five, spell chance (0x4D), spell, skill with the mastery's bits 0x40 and 0x80, six resistances (0x50; 200 immune), how many characters it strikes (0x56), i16 quest item (0x58), i32 full hit points (0x5C), armor class, experience and speed (neither used), recovery left (0x6C), u16 radius, height, speed at 0x78 (some of the original's maps hold a radius or height unlike the kind's, and it counts; in the game one larger than every kind of `dmonlist.bin`, which only a damaged save has, is taken from the kind: `World::placeMonsters`), 3 × i16 position at 0x7E, velocity at 0x84, u16 yaw at 0x8A (0 in every initial state), i16 sector at 0x8E, 3 × i16 start position at 0x92 (equal to the position); the rest is decoded with monsters (M8). The kind is confirmed by the names on all 20 distinct monsters (a lich boss is a lich, a spider queen a spider). 76 monsters in all maps, most maps start with 0 or 1; the others come from spawn points |
| Objects | u32 count, 100 bytes each: the items on the ground (348 in all maps; M6): u16 kind (its id in `dobjlist.bin`, the "Sprite Index" of the item; 0 in a few), u16 its record in `dobjlist.bin` (one off in a few), 3 × i32 position, i16 sector at +28 (0 outdoors), the item at +36 (i32 its number in `ITEMS.TXT`, then 24 bytes); the rest is decoded with items (M7) |
| Chests | u32 count, 4204 bytes each: u16 type, u16 flags, 140 items of 28 bytes (i32 the number in `ITEMS.TXT`, or −1…−6 a random item of that treasure level, 0 an empty slot; `data::chestItems`), 140 × i16 inventory grid. Flags (read from the exe): 1 trapped, 2 its items laid out, at its first opening: the grid then holds the slot + 1 in the cell an item starts at and −(1 + that cell) in the others it covers. The original makes the random items of every chest each time it loads the map, so that those not opened may stand in a save as they were. `data::writeDlv` and `writeDdm` write a state back, checked on all 67 maps and on every save |
| Doors | as many as the BLV door count (200 in every map), 80 bytes each: u32 attributes, u32 id, u32 time since triggered, 3 × i32 direction (16.16), i32 move length, i32 open speed, i32 close speed, 8 run-time pointers, u16 vertex, face, sector and offset counts, u16 state (0 closed, 1 opening, 2 open, 3 closing, read from the exe; 0 and 2 in the initial states), 2 bytes padding |
| Door data | the BLV door data size: per door, i16 arrays of vertex ids, face ids, sector ids, texture delta u (per face), texture delta v (per face), x, y, z offsets; the offsets equal the BLV positions of the door vertices |
| Event variables | 200 bytes |
| Time | 56 bytes (read from the exe and from saves): u64 when the party last left the map, in game ticks; of an outdoor map char[12] its sky, a texture of `bitmaps.lod`, at +8; its fog at +0x14: u32 flags (bit 0 on), i32 where it begins at +0x18, i32 where it is whole at +0x1c (found in the exe: 0x47c3a6; 08); the rest is not understood |

## Events: EVT + STR

- `*.evt` (icons.lod, packed like the other files of icons.lod) — map script bytecode, verified in M6 on the scripts of all 67 maps of `MapStats.txt` and `global.evt` (byte layout in `src/data/include/mm6r/data/evt.h`): records one after another, each a u8 length of the rest, u16 event id, u8 step, u8 opcode and the arguments. The records of an event are contiguous; step numbers are not unique (the hint of a face shares step 0 with the first action) and decrease only once in all the scripts. Triggers — click on a face/decoration, entering a zone, timer, conversation.
- `*.str` — the strings events refer to by number: NUL-terminated, one after another, numbered from 0.
- Global events: `global.evt` in `icons.lod` (no `global.str`).
- The scripts of the 68 files hold 2 859 events and 14 433 records with 43 opcodes, 1 to 43. Each opcode has a fixed argument size; the six that name a texture, a sprite or a map end with a NUL-terminated name. The opcode table is `src/data/include/mm6r/data/evt_opcodes_mm6.inc`: the argument sizes are verified on every record, the meanings are marked verified one by one against the original; four opcodes (20, 27, 28, 33) are not identified yet (open-questions.md). `icons.lod` holds 15 more `*.evt` that no map uses (`out`, `dbm1`–`dbm5` and others); they are not part of the corpus.
- MoveToMap (6, `data::moveToMapOf`, M6): 26 bytes, then the map's file name: i32 x, y, z, yaw (2048 to a turn), pitch and vertical speed (all 0 but one pitch of 50), u8 the entrance (a house of `2DEvents.txt`, "Dungeon Ent", "Castle Entrance", "Hive Ent": 153–203, with its name, picture, a restriction such as "Need Key" and its text; 0 on the 189 others), u8 the dialog, the picture of the panel shown before the move, an index into the exe's table of them (read from the exe, ADR-0013; `entrances` of `rules/mm6.json`): 1 Castle, 2 Dungeon, 3 IDOOR, 4 ISECDOOR, 5 ISTAIRDN, 6 ISTAIRUP, 7 ITRAP, 8 Outside (1, 5, 6 and 8 measured); a move naming an entrance or a dialog shows a panel, one naming neither none, then the name, "0" for the map the party is on (130 of the 229). A 0 among x, y, z and yaw names no value: some moves to another map give (0, 0, 0) (08).
- Compare (14), Add (16), Subtract (17), Set (18): u8 a variable, i32 a value; Compare then u8 the step it jumps to when the test holds. The variables the party keeps (`data::EvtVariable`, M6) are taken from what the scripts do with them: 16 a quest bit (Quests.txt; set when a quest is given, cleared when it is done), 17 an item of ITEMS.TXT (Add gives it, Compare looks for it: the key of Goblinwatch, the letters), 21 the gold (Compare against falling sums), 205 an auto note (Autonote.txt; Set by the obelisks). The other numbers, from 2 to 226, belong to the characters (statistics, experience, awards) and to the map; they are read with the party (M7).
- SetNpcTopic (39) (`data::npcTopicOf`, M6): u32 a person of NPCdata.txt, u8 which of their three topics (0–2; all three are used), u32 the event that topic becomes. MoveNpc (40) (`data::npcMoveOf`): u32 a person, u32 the house of 2DEvents.txt they move into, 0 when they leave (19 of the 30).
- SetTimer (31) and OnLongTimer (38) (`data::timerOf`, M6): 10 bytes: u8 flags for once a year, a month and a week, u8 the hour, minute and second of the day, u32 an interval in half-minutes (the meaning of the fields as OpenEnroth describes MM7's timers; the corpus agrees: traps every 10, random sounds every 1, wells and fountains once a week or a month, and once a day at 00:00:01 or at 12). Like OnLoadMap the record marks where what the timer runs starts in its event: at step 0 for a trap, after the Exit of what clicking a well does for the well's refill. A SetTimer of the Temple of the Sun (`t4.evt`) has hours of 21 to 244 and no interval (open-questions.md).

## Fonts (`icons.lod`)

`*.fnt` (`data::Font`, M6), unpacked: u8 first and last character (31 and 255), u8 8, two zero bytes, u8 the height in pixels (19 in `ARRUS.FNT`), zeros up to 0x20; then 256 glyphs of 12 bytes, i32 space before, width and space after; 256 u32 offsets of their pixels from 0x1020; then the pixels, a byte each in rows of the glyph's width: 0 clear, 1 the shadow, 255 the letter. 13 of the 14 fonts have this layout; `calig.fnt` keeps its glyphs otherwise (not read).

## Text tables (`icons.lod`)

`dchest.bin` (icons.lod, `data::ChestList`): u32 count, 36 bytes a kind of chest: its name (32 bytes), u8 columns and rows of its grid, u16 its picture (CHEST0<n>); the 8 kinds of MM6 all have 14 x 10 cells, as the 140 items a chest of a map keeps.

`Spells.txt` (`data::SpellTable`, M7): a header row per school, then its 11 spells: 0 the number (1 to 99, as a spellbook's Mod1 S<n> names it), 1 the number in the school, 2 the name, 3 the resistance, 4 the short name, 5 to 7 the spell points at Normal, Expert and Master, 8 the description, 9 to 11 what it does by mastery.

`icons.lod` of MM6 holds 30 tables (verified in M1): `2DEvents.txt` (houses/shops/guilds), `Autonote.txt`, `Autonotes.txt`, `Awards.txt`, `Class.txt`, `errorlog.txt`, `GLOBAL.TXT`, `ITEMS.TXT`, `MapStats.txt`, `Merchant.txt`, `MONSTERS.TXT`, `npcbtb.txt`, `NPCdata.txt`, `npcnames.txt`, `NPCNews.txt`, `npcprof.txt`, `npctext.txt`, `npctopic.txt`, `passwords.txt`, `PROFTEXT.txt`, `Quests.txt`, `RNDITEMS.TXT`, `Scroll.txt`, `SKILLDES.TXT`, `SPCITEMS.TXT`, `Spells.txt`, `stats.txt`, `STDITEMS.TXT`, `Trans.txt`, `USEITEMS.TXT`. There is no `hostile.txt` or `potion.txt` in MM6. Columns are verified table by table when each table gets its class.

Format (verified on all 30): Excel "Text (Tab delimited)" export. Records end with CRLF, fields are separated by tabs, the first 1–3 rows are headers. A field that starts with a quote is quoted: it may contain tabs and line breaks (a bare LF inside a field; multi-line texts in `npctext.txt`, `PROFTEXT.txt`, `Scroll.txt`), and a doubled quote stands for one quote. Text is in Windows-1252 (curly quotes, dashes, ellipsis: bytes 0x85, 0x91–0x97).

Parser: `data::TabTable` splits a table into rows and cells and keeps the original bytes; it does not interpret headers or convert the encoding. Specific tables are separate classes with typed access and unit tests on synthetic fixtures.

PCX images (M7, `data::decodePcx`): the screens of the interface in icons.lod (`Makeme.pcx`, borders; 19 in all) are ZSoft PCX files inside data entries: 8 bits a pixel, run-length encoded (a byte 0xC0 | n repeats the next n times), either with a 256-colour palette after the image or as three planes of 8 bits; all 19 decode. `AssetCatalog::icon` reads them like the other icons.

Items (M7): `ITEMS.TXT` (`data::ItemTable`) gives per item its picture, name, value, equip stat (Weapon, Weapon2, Weapon1or2, WeaponW, Missile, Armor, Shield, Helm, Belt, Cloak, Gauntlets, Boots, Ring, Amulet and others that are not worn), skill group, Mod1 (the dice of a weapon, `3d3`; the armor class of armor; `S<n>` a spell; `P<n>` a potion), Mod2 (a weapon's bonus to attack and damage, armor's to armor class), the name until identified and the sprite. `STDITEMS.TXT` (`data::StandardBonusTable`): 14 standard bonuses after the row `Bonus Stat`, each a statistic, the suffix of the name and its chance in 9 groups (armor to amulet), and after the row `lvl` the least and most strength by treasure level. `SPCITEMS.TXT` (`data::SpecialBonusTable`): 59 special bonuses, each a description, the name added, its chance in 12 groups (W1, W2, missile, then as in STDITEMS), the value (gold added, `500`, or times, `X 2`; its number `worth`) and a level A–D; the rows `A= 3 to 4` … give the treasure levels of each level. `RNDITEMS.TXT` (`data::RandomItemTable`): per item number its chance at treasure levels 1–6, then the chances by level of a standard and a special bonus, and of a special one for weapons.

`stats.txt`, `SKILLDES.TXT` and `Class.txt` (`game::MapSource`, M7): below a header row, a row each: its name, then its description (quoted where it holds commas or line breaks). `stats.txt` has 25 rows (Might, Intellect, Personality, Endurance, Accuracy, Speed, Luck, Hit Points, Armor Class, Spell Points, Condition, Quick Spell, Age, Level, Experience, Attack Bonus, Attack Damage, Shoot Bonus, Shoot Damage, Fire, Electricity, Cold, Poison, Magic, Skill Points); `SKILLDES.TXT` 31 (Staff to Learning, the order of saves), each with its description and its Normal, Expert and Master texts in columns 2–4; `Class.txt` a row per class and tier (Knight, Cavalier, Champion…). What a label of the character window tells (06) comes from them.

`MapStats.txt` (`data::MapStats`, M5): three header rows, then one row per map: column 0 its number, 1 its name as the game shows it, 2 its file (`OutE3.Odm`, `D01.Blv`, letter case as stored), 3 reset, 4 first visit day, 5 refill (days until the monsters come back: 7 for the Hive, 168 for New Sorpigal, 672 for Goblinwatch), 6 locks and 7 traps (0–10), 8 treasure (0–6), 9 the chance of an encounter while resting (%), 10–12 the shares of the map's three monsters (%), then for each monster its picture without the variant letter (`Goblin` for `GoblinA`; `0` for none), name (the exe does not read it), difficulty (1–5) and group size (" 3-5": the numbers before and after the dash), 25 the music track, 26 the designer. Read so far (`data::MapStats::Map`): the name, the file, refill, treasure, the encounter chance and the three monsters. The figures a walkthrough gives per location (respawn, locks, traps, encounters on rest) agree with them (checked for New Sorpigal, Goblinwatch, Hermit's Isle and the Hive). Every map of `games.lod` has a row. `assets::AssetCatalog::mapStats` holds the table.

`MONSTERS.TXT` (`data::MonsterTable`, M8): four header rows, then one row per kind of monster, read as the exe reads it (the exe's reader of the table): column 0 the kind's number, as `dmonlist.bin` numbers it (1–173, one row each), 1 the name of its pictures (`ArcherA`), 2 its name, 3 level, 4 hit points and 6 experience (quoted, "1,080": the number before the first comma is thousands), 5 armour class, 7 treasure (`<chance>%<gold dice>+L<item level><item kind>`, every part optional: gold dice without a chance are always given, "0" gives nothing), 8 quest, 9 flies (Y/N), 10 how far it roams (Short, Med, Long, Free), 11 its behaviour (Normal, Aggress, Wimp, Suicidal), 12 hostility, 13 speed, 14 recovery, 15 whom it attacks first (letters, as written), 16 what its hits also do (Curse, BrkArmor; "x2" after it is the times), 17–19 the first attack (type, damage dice `AdB+C`, missile), 20 the chance of the second attack (%), 21–23 the second attack, 24 the chance of the spell (%), 25 the spell (`"Fire Bolt,N,4"`: name, mastery N/E/M, skill), 26–31 the resistances to fire, electricity, cold, poison, physical and magic (a number or `Imm`), 32 unused. The first empty cell ends a row (the exe reads no further cells); in MM6 no row has one. A bare number as damage is that many dice of one side. The words of the attacks, missiles, bonus and spell are kept as written; the rules give them meaning. `assets::AssetCatalog::monsterKinds` holds the table.

`ITEMS.TXT` (`data::ItemTable`, M6): two header rows, the empty item 0, then the 580 items, numbered in column 0 as maps and chests name them (299 and 399 are blank rows): 1 its icon in icons.lod, 2 its name, 3 its value in gold, 4 and 5 how it is equipped and its skill, 6–8 its damage or armour, material and the like, 9 how hard it is to identify and repair (ID/Rep/St; 0: known at once, `difficulty`), 10 its name until identified, 11 its object kind on the ground (`dobjlist.bin`), 12–14 its shape and place on the doll, 15 its description in quotes (`notes`, read without them).

`2DEvents.txt` (`data::HouseTable`, M6): two header rows, then one row per house (557), numbered in column 0 as the map scripts enter them (SpeakInHouse; every number they use is in the table except 600 and 601, the endings, 08): 2 its type (`Weapon Shop`, `Stables`, `House R1`, `Dungeon Ent`...), 3 the map it stands on as noted (`E3`, `"D1,N isle"`), 4 its picture (`House::picture`): numbered from 1 in a table of the exe that names its video of `anims/*.vid`, its panel's background and its proprietor's portrait (118 of them, `housePictures` of `rules/mm6.json`, 08; 45 `stables`, 46 `ship`, 111 `d01`); the 31 blank rows named "House" have 0, 5 its name, 6 and 7 the proprietor's name and title, 8 a picture, 9 state, 10–12 reputation, personality and a price factor (`1.5`), 13–15 what it offers (shops: `L1 Weap`; stables and boats: the designers' notes of their journeys, which the game takes from the exe, 08), 16 notes, 18 and 19 the hours it opens and closes (empty for homes and entrances), 20 to 23 a picture, map, restrictions and text (an entrance: its picture on its panel, `House::icon`, "Dungeon" in icons.lod, and the word of its way in, `House::enter`, "Enter"); eight houses lead on to a map (read from the exe; `House::exitPicture`, `exitMap`, `exitQuest`): 20 the picture as the dialogs of moves number theirs, 21 the map by its row of `MapStats.txt`, 22 above 0 the quest bit it is open with, below 0 which of the exe's six places of the sewer it comes out at, 24 a denial text the exe does not show. `Trans.txt` (`MapSource::transitions`): what an entrance tells of what lies behind it, by its house number (column 0), the text in column 1 in quotes. `GLOBAL.TXT` (`data::NumberedText`): the game's own interface strings, column 0 their number, 1 the text (414: the opening hours of a closed house, 472 and 473: am and pm). `npctopic.txt` and `npctext.txt` have the same layout: the topics of conversations and what people say. `NPCdata.txt` (`data::NpcTable`, M6): two header rows, then the 398 particular people: 0 number, 1 name, 2 portrait (`NPC<n>` in icons.lod), 3–5 state, fame, reputation, 6 the house they are in (2DEvents.txt; every one exists), 7 profession, 8 and 9 whether they join and give news, 10–12 up to three events they talk about, 13 notes. An event's number is also its topic in `npctopic.txt`, and the event of that number in `global.evt` is what talking runs; `global.evt` has no strings of its own: its messages are lines of `npctext.txt` (topic 1, "The Letter", runs global event 1, which shows text 3). The topics `global.evt` lacks are the game's own: teaching a skill to expert or master (200–259), joining a guild (381–397), the bounty hunt (399), the arena's award (400), "I lost it" (45).

## Tables of the exe (M7)

Some mechanics the original keeps in `MM6.exe` itself, as static arrays of its initialized data (`.data`, 44 KB in the file); the resources of the exe hold only icons, cursors, one bitmap, three dialogs and the version. A table is found by a value known from the game and read as a format; its facts go into `rules/mm6.json` (hard rule 2), never the bytes. The offsets below are file offsets in the English `MM6.exe` of 851 968 bytes (SHA-256 `fe3adb9e…f4d7`); the classes are in the order of the exe, Knight, Cleric, Sorcerer, Paladin, Archer, Druid (the order of the class list of the party creation screen, by columns).

| Offset | Layout | What it is | Checked |
| --- | --- | --- | --- |
| — | 118 × 16 bytes | the pictures of houses (08) | the houses of New Sorpigal |
| `0xC2630` | 6 × u8, 2 bytes, 6 × u8 | HP and SP of a class at level 0 (Knight 30, Cleric 20, Sorcerer 20, Paladin 25, Archer 25, Druid 20; SP 0, 10, 10, 5, 5, 10) | 16 characters in the original (08) |
| `0xC2640` | 18 × u8, then 18 × u8 after 2 bytes | HP and SP a level gives, by class and rank (base, first and second promotion) | 8 characters; the class descriptions of the game; mm6world.ru |
| `0xC2668` | 6 × 7 × u8 | the statistics a class starts with (Might, Intellect, Personality, Endurance, Accuracy, Speed, Luck) | the party creation screen, all six classes |
| `0xC2694` | 6 × 31 × u8 | what a class can do with each skill (SKILLDES.TXT order): 0 never, 1 starts with it, 2 offered at the creation of the party, 3 learned in the game | the creation screen (starting skills of all six, the offered ones of three); the GameFAQs guide and mm6world.ru for who can learn what (08) |
| `0xC2860` | 29 × i16, then 29 × i8 after 2 bytes | the steps of a statistic and their effect: 500, 400, 350, 300, 275, 250, 225, 200, 175, 150, 125, 100, 75, 50, 40, 35, 30, 25, 21, 19, 17, 15, 13, 11, 9, 7, 5, 3, 0 give 30, 25, 20, 19 … 1, 0, −1 … −6 | Attack and Shoot of the character window; HP and SP of 8 characters; mm6world.ru |
| `0xC276C` | 17 × i32 | the priority of conditions: the first a character has is its main one, shown and applied (eradicated, stoned, dead, unconscious, asleep, paralyzed, the diseases and poisons from the worst, insane, drunk, afraid, weak, cursed) | the character window, two conditions on each of two characters |
| `0xC27B4` | 7 × 18 × u8 | the percent of each statistic (rows Might … Luck) under each condition (columns in the order of saves, the last good): afraid 120, 50, 50, 100, 50, 120, 100, drunk 50, 25, 25, 50, 10, 20, 200 | the character window under afraid, drunk, insane, poison and disease: 35 values |
| `0xC3F20` | 36 × 32 bytes, then 20 × 3 × u8 at `0xC43A0` | the journeys of stables and boats (08) | the coach of New Sorpigal; the walkthroughs |

The skills, classes, steps of statistics and conditions are in `rules/mm6.json` (`skills`, `classes`, `statisticEffects`, `conditions`, `conditionPriority`, 04).

The map of the whole 44 KB (M7, read from the exe: each region cut where the code names an address, what names it read in the decompiled code). The game's own regions are mapped below; the rest is the C runtime and zlib 1.0.4 (about 7 KB: the character classes of `ctype`, the floating point constants, the deflate tables, their messages) and the strings (about 13.6 KB: 156 file names, some 800 names of pictures, sounds and sections, 141 formats of lines, some 60 messages of errors and of the CD, the window's title — no text the player reads, those being in GLOBAL.TXT). Where: the key the facts are in; "M8" and on, the milestone that takes them (the system is not there yet); "engine", what the remake does not need (its own renderer, sound, files); "state", variables that only start with a value.

| Offsets | What it is | Where |
| --- | --- | --- |
| `0xBC1DC` | the phase of the moon by day of the month (28 × u8) | `clock.moon` (MOON_3 where the exe repeats MOON_2, 08) |
| `0xBC1F8` | the notes under each tab of the book of notes (5 × 48 × i16) | `notes.tabs` |
| `0xBC3D8`–`0xBCABB` | the spellbook: the pictures of the schools, the places of the spells' icons, buttons and names | `ui/spell_book.json` (the names' places, ours) |
| `0xBCABC`–`0xBCB13` | the slots of Lloyd's Beacon, the buttons of Town Portal | M8 |
| `0xBCDD8`–`0xBCDF7` | the screen open; the marker of the options; the portraits' hit areas | state; M9; ours |
| `0xBCDF8`–`0xBD019` | the paper doll: the places of armour, bodies, arms, off hand, rings | `ui/paper_doll.json` |
| `0xBD01A` | the hot spots of the stats page | `character_stats.json` |
| `0xBD0E8` | the colours of the awards by number (6 × RGB) | `ui/awards.json` |
| `0xBD0FC` | the columns of the original's party panel | ours |
| `0xBD10C` | the lift of a monster's picture on its card by family | `monsterCard.familyLift` |
| `0xBD14C` | where the grid of each chest begins | `chests.gridAt` |
| `0xBD20C`–`0xBD9CB` | the formats of the character window's, Quick Reference's and the cards' lines | the layouts (re-laid) |
| `0xBDBD4`–`0xBE34B` | the object each spell launches; each spell's points and recovery by mastery (100 × 2 × 3 × i16); the spell of each wand | M8 |
| `0xBE3B8`–`0xBE417` | six fixed places of arrival (x, y, z, yaw) for a house whose restriction is −n | with the houses that use them |
| `0xBE5D8`–`0xBE75B` | the scale of the mark of a hit by damage; the heights of the marks over monsters | M8 |
| `0xBE75C` | the rating notice, obfuscated, not used | — |
| `0xBE7F8` | the places of 1–6 portraits in a house's panel | ours (`HouseScreen`) |
| `0xBE888` | the pictures of houses (118 × 16 bytes; +0xC the kind of dialog, +0xD the proprietor's voice) | `housePictures`; the voices M9 |
| `0xBEFF8` | the pictures of the entrance panels | `entrances.pictures` |
| `0xBF8A0` | the slot of each equip type | `rules::slotFor` |
| `0xBF8B4` | the sex of a street person by monster kind | `street.sexOfKind` |
| `0xC0368` | the window of load and save | M9 |
| `0xC0388` | the chances of a monster's variants A, B, C by difficulty (5 rows × 3 × u16; the first unused, C never read) | `spawn.variants` |
| `0xC03A8` | the level of a random item by its level and the map's treasure level (7 × 7 × 2 × u8) | `chests.levels` (08) |
| `0xC083C`–`0xC0A2B` | the window's title, the requests for the second CD | engine |
| `0xC0F34` | the skill of each skill group of items | `rules::hasSkillFor` (by the group's name) |
| `0xC1034` | the columns of npcBTB.txt | engine (read by header) |
| `0xC13F0`, `0xC15D0` | the portraits of street men and women | `street.menPortraits`, `street.womenPortraits` |
| `0xC1874`–`0xC18BB` | the skies picked at random | M10 (open-questions.md) |
| `0xC1F18` | the chances of fog of each outdoor map | M10 |
| `0xC1F98`–`0xC201F` | the destinations of Town Portal | M8 |
| `0xC2040`–`0xC20CF` | the pictures of the doll's bodies and arms by face | `ui/paper_doll.json` |
| `0xC20D0`–`0xC2627` | the voices of the faces; each reaction's voices and faces (103 × 8 bytes) | `portraits` (the faces); the voices M9 |
| `0xC2628` | the faces' places in the original's party bar | ours |
| `0xC2630`–`0xC274F` | the classes (the table above) | `classes` |
| `0xC2750` | the recovery of an attack by skill group | M8 |
| `0xC276C`–`0xC28B8` | conditions, age, steps of statistics (the table above) | `conditionPriority`, `conditions`, `characterAge`, `statisticEffects` |
| `0xC28D0`–`0xC28DF` | the hirelings' portraits on the original's screen; the spells on the party that end with their caster | ours; M8 |
| `0xC28E0` | the sounds of the spells | M9 |
| `0xC29A8` | the deeds the people of the streets tell | `street.deeds` |
| `0xC2DA8`–`0xC3AAB` | the renderer's debug font; the counter of screenshots | engine |
| `0xC3B74` | the doors' sounds by map | M9 |
| `0xC3D60` | the shelves of the shops | `shops.kinds[].shelf` |
| `0xC3DAE` | the items a topic of a person takes (event 45) | with the topics that use it |
| `0xC3E10` | the guilds' prices of membership | `teachers.membership.prices` |
| `0xC3E68` | the pictures over the video of house 165 | with that house |
| `0xC3E80` | the level each training hall trains up to | `training.maximumLevels` |
| `0xC3F20`–`0xC43DB` | the journeys (the table above) | `journeys` |
| `0xC43DC`–`0xC480F` | the goods of shops, usual and Special | `shops.goods`, `shops.kinds[].goods` |
| `0xC4810` | the places monsters appear in the arena | M8 |
| `0xC48B0` | how many of a school's first spells each guild sells | `shops.guilds.spellsSold` |

## Cursors of the exe (M8)

The cursors of the game are Windows resources of `MM6.exe` (ADR-0014; `data::readExeCursor`): `ARROW` and `TARGET`, the target shown while a spell waits for the monster it is cast on (32 × 32, 1 bit). The PE file: at 0x3C the offset of `PE\0\0`, the file header (u16 the sections at +6, u16 the optional header's size at +20), the optional header (u16 magic 0x10B, PE32+ 0x20B; the RVA of the resource directory at +112, PE32+ +128), 40 bytes a section (+8 virtual size, +12 RVA, +16 raw size, +20 raw offset). The resources: three levels of directories — type, name or number, language — each with u16 named and u16 numbered entries at +12 and +14, then 8 bytes an entry (its name, an offset of a UTF-16 string with its u16 length, with the high bit, or its number; the offset of the next directory with the high bit, or of the data's RVA and size). A cursor group (type 12) is u16 0, u16 2, u16 the count, then 14 bytes a cursor, its number at +12; the cursor itself (type 1, by that number) is u16 hot x, u16 hot y, then a Windows bitmap of 1 bit twice as high as the cursor: 40 bytes of header, 2 colours (B, G, R, 0), the colour mask and the transparency mask, rows of 4-byte multiples from the bottom up. A pixel is transparent where the transparency bit is set and the colour bit not, else of the colour its bit names.

## Original saves

A `.mm6` save is a LOD archive with directory `chapter`, the same layout as `new.lod`: `party.bin`, `clock.bin`, `header.bin`, `npcdata.bin`, `overlay.bin`, the states of visited maps (`*.dlv`, `*.ddm`, packed like in `games.lod`) and `image.pcx`. `party.bin` holds the party's position at +40 (3 × i32 x, y, z of the feet, i32 yaw at +52, 2048 to a turn, 0 east) and the game's clock at +152 (u64, 256 to a game minute; 08), read from saves of the original in M5 and M6. `header.bin` (100 bytes, read from the exe): the save's name (20 bytes) at 0, the file of the map the party is on (20 bytes) at 20, i64 the game time at 0x28; of two entries of that name the first counts (`data::parseSaveHeader`). A save is played on (`--party`, the Load window; M8): its party on its map where it stood, at its time, the maps' states read from its own `*.dlv` and `*.ddm` (`data::loadIndoorMap` with `saved`, `game::LodMapSource::setSaved`). `npcdata.bin` (24 000 bytes, read from the exe) holds the 400 people of NPCdata.txt, 0x3C bytes each by number: the columns of the table but for the name (`data::SavedPerson`): the portrait at +4, the flag 0x80 at +8 while one is with the party (one hired has it too and is known among the hirelings by the name), fame, reputation, the house they are in now at +0x14, profession, Join, News, their three topics as they are now at +0x24, at +0x34 whether they did today what they do once a day, at +0x38 the item of NPCNews.txt they tell (from 0; 0 also while none is picked); a new game's are the table's (`data::newPeople`, checked on the saves). Importing them is a goal (ADR-0010): the party in M7, the rest in M9. Parsers keep the fields they do not interpret, so that export stays possible.

How the original saves (read from the exe, FUN_0044f320, FUN_0044fef0, FUN_0044ee50): `new.lod` is brought up to date and copied to the save's file, or on leaving a map to `AutoSave.MM6`; nothing is saved in the Arena (`zArena.blv`). `party.bin`, `clock.bin`, `overlay.bin` and `npcdata.bin` are its memory as it is and are read back so; only the pointers to the names of the people and of the two hirelings are put right after loading, so that in a file it matters only whether a hireling's is 0. The party stands in `party.bin` twice, x, y, z, yaw and pitch at +0x28 and again at +0x3C, as the frame last drawn had it: it is saved from the second; seven i32 from +0xA0 are the year, the month, the week of the month, the day, the hour, the minute and the second of the time at +0x98 (the month, the week and the day from 0); the height a fall is counted from is at +0x74. A new game's `new.lod` is made of the second half of the entries of `games.lod`, the maps' states. `data::writePartySave` writes `party.bin` over the one it was read from (ADR-0015). The days without rest at +0xFC are a byte. Every place of `party.bin` the exe names by its address was gone through (2026-12-13). Of the party: whether it flies, an i32 at +0x78; the people of `NPCdata.txt` with it besides its hirelings, a byte at +0x96 (counted anew only as they come and go); how many times it died, an i32 at +0xE8, and was put in prison at +0xF0, its victories in the Arena by level, 4 bytes at +0x14E (the numbers in the texts of the awards 82 to 87); the item in the hand, 28 bytes at +0x5BAC; till when the hit and spell points that worn items and spells give and take by time are counted, u64 at +0x5BCC: what is missing there the original counts at once after loading, so that a 0 gives and takes all of the game's time. The rest is of the moment: the last frame's height and steps (+0x50 to +0x74; the speed up or down is +0x5C, found in the exe: 0x908ccc, read by the indoor movement at 0x463a23, written 0 by ours, for a speed kept from a new game's -50 has the original shake the view after loading until a jump), whether it walks or runs (+0x17C), the turns (+0x1C0), the redrawing (+0x5BC8), Armageddon under way (+0xFCC8), and 40 bytes at +0x198: the numbers 0 to 39 in a random order, shuffled as a new game begins. Nothing reads them: their address stands in the exe once, in the command that writes them, no list before them is read so far, and the party's own functions do not touch them; they only go into the save and back with the block. The saves with 0 there play on as well. Of a character what is not read is the picture of its face now (+0x157C to +0x1588) and places that are 0 in every save. The bits and textures of the faces that events changed are not in a save of the original either.

The party of `party.bin` (M7, `data/party_save.h`; 64 720 bytes): the last town, where Town Portal goes below Master, a byte at +0x8B (a MapStats row; read from the exe), i32 food at +0xBC, gold at +0xE0, gold in the bank at +0xE4, the quest bits at +0xFD (64 bytes: quest n its bit n) and the auto notes at +0x13D (16 bytes: note n its bit n - 1), the high bit of a byte first (measured in the original, M7: a bit set in a save, the book showing its quest or note), of each tavern (the houses 92-112) a bit of whether the party drank there at +0x180 (3 bytes, the high bit first) and the tip told there at +0x183 (21 bytes; read from the exe, zero in every save at hand), the time from which the Seer grants a new pilgrimage at +0x5C1C (i64 game ticks; read from the exe), the three town halls' bounties (the kinds of monsters at +0x155 and whether killed at +0x158, a byte each, the times a new one is given from at +0x5BD4, i64 each) and the number collected at +0xF4 (i32; read from the exe), and from +0x2C4 the four characters, 5660 bytes each. The meaning of the fields was taken from GrayFace's MMExtension (its structures of the game's memory, where the party has the same layout) and checked on saves of the original: the characters of Quick Start, saves given other skills, masteries and classes (08), and the corpus test over every save in `MM6R_SAVES_PATH` (10). A character:

| Offset | Field |
| --- | --- |
| +0x00 | u8 face |
| +0x01 | char[16] name |
| +0x11, +0x12 | u8 sex; u8 class, the row of Class.txt from 0 (tier included) |
| +0x14 | 7 × (i16 base, i16 bonus): Might, Intellect, Personality, Endurance, Speed, Accuracy, Luck — Speed before Accuracy, unlike the tables of the exe |
| +0x30 | i16 armor class bonus, level, level bonus, age bonus |
| +0x60 | u8 × 31 skills in the order of SKILLDES.TXT: the level in the low 6 bits, 0x40 Expert, 0x80 Master |
| +0x7F | awards, a bit each: award n of `Awards.txt` is the bit 0x80 >> (n mod 8) of byte n / 8 (measured on awards 56, 64 and 71) |
| +0xBF | u8 × 100: 1 for each spell known (Spells.txt) |
| +0x144 | 138 items, 28 bytes each: i32 number (ITEMS.TXT), standard bonus and its strength, special bonus, charges, u32 flags (1: identified), u8 body location (the slot + 1), u8 maximum charges, 2 bytes |
| +0x105C | i32 × 126 the bag, 14 cells by 9 rows: the item's index + 1 in the cell where it starts, −(1 + that cell) in the others it covers |
| +0x1254 | 5 × (i16 base, i16 bonus) resistances: fire, cold, electricity, poison, magic |
| +0x1268 | 16 spells on the character, 16 bytes each (read from the exe): i64 the game time it ends at (0 none), u16 power, u16 mastery, u16 its picture on the screen, u8 the caster + 1, u8 flags (1: given by a hireling); the party's 16 at +0x1C4 of party.bin |
| +0x137C | u16 the recovery left, in ticks (read from the exe) |
| +0x1380 | i64 × 17 conditions: when each began, 0 none |
| +0x1410 | i32 skill points, HP, SP, birth year; i64 experience at +0x1420 |
| +0x1428 | i32 × 16 equipment: the item's index + 1, 0 none (off hand, main hand, bow, armor, …) |
| +0x152E | u8 the school the spellbook is open at (from 0, read from the exe: a new game sets the character's first) |
| +0x152F | u8 quick spell |
| +0x1530 | 64 bytes of the bits events keep of the character, the high bit of a byte first (read from the exe) |
| +0x158C | 5 Lloyd's Beacons, 28 bytes each (read from the exe): i64 when it fades (0 none), i32 x, y, z, i16 yaw, pitch, i16 not known, i16 the map's place among the maps of `games.lod`, from 0; its picture is `lloyd<character><slot>.pcx` of the save, both from 1 |
| +0x1618, +0x1619 | u8 how many times it cast Divine Intervention and Armageddon today (read from the exe) |

The shops in `party.bin` (read from the exe; the saves of the corpus with goods in them agree): at +0x5C24, i64 × 73 by place, when each makes its goods anew (a shop's place is its house of `2DEvents.txt`, 0–46; a guild's its house less 72, the guilds 119–144 at 47–72: found in the exe at 0x4a46a5 and 0x4a46d1; `SavedParty::placeOfHouse`); at +0x5E6C the usual goods of the houses 0–46, 12 items of 28 bytes each; right behind them, at +0x9C1C, the Special goods of the same houses and then the books of the guilds, the places 47–72. An item of number 0 is an empty place. The six counters of days of the events (variables 216–221) are at +0x5BEC, i64 each, when each began. `World::importGoods` and `exportGoods` take the goods in and write them back.

The age is the year of the clock minus the birth year (26 for a character born in 1139, on 1 January 1165). The full HP and SP are not stored: the game computes them (08); the stored ones are the current.

## Implementation order

1. LOD + zlib + directory → `mm6tool list/extract`.
2. Palettes and textures → PNG dump (locally, not in git).
3. Text tables → JSON dump for debugging.
4. Sprites and `dsft.bin`.
5. BLV/DLV → indoor rendering.
6. ODM/DDM → outdoor rendering.
7. EVT/STR → interpreter.
