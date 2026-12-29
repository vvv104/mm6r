# 07. Art pack and graphics replacement

## Principle

Every visual resource has a **stable key** derived from the original data. `assets::Resolver` looks the key up in the art pack; if not found, it takes the original from the player's data. So the game works at any stage of art readiness, and replacement progress is measurable.

## Keys

| Type | Key | Example |
| --- | --- | --- |
| World texture | `tex/<name from bitmaps.lod>` | `tex/wtrtyl` |
| Icon/interface | `ui/<name from icons.lod>` | `ui/footer` |
| Portrait | `portrait/<name>` | `portrait/pc01-01` |
| Item | `item/<icon name>` | `item/sword01` |
| Monster | `monster/<id from dmonlist.bin>` | `monster/goblin_a` |
| Decoration | `decor/<id from ddeclist.bin>` | `decor/tree07` |
| Object/projectile | `object/<id from dobjlist.bin>` | `object/fireball` |
| Sprite (fallback) | `sprite/<name from sprites.lod>` | — |

Keys (other than the examples) do not go into the repository; they are generated locally by `mm6tool inventory`.

## Art pack structure

```
artpack/
  manifest.json
  textures/tex/wtrtyl/albedo.ktx2  normal.ktx2  orm.ktx2
  ui/footer.png  (9-slice in manifest)
  models/monster/goblin_a/model.glb
  fonts/main.ttf
```

`manifest.json`:

```json
{
  "name": "mm6r-hd", "version": "0.3.0", "license": "CC-BY-SA-4.0",
  "entries": {
    "tex/wtrtyl": { "albedo": "textures/tex/wtrtyl/albedo.ktx2",
                    "normal": "textures/tex/wtrtyl/normal.ktx2",
                    "orm": "textures/tex/wtrtyl/orm.ktx2", "scale": 1.0 },
    "ui/footer":  { "image": "ui/footer.png", "slice": [24, 24, 24, 24] },
    "monster/goblin_a": { "model": "models/monster/goblin_a/model.glb",
                          "clips": { "idle": "Idle", "walk": "Walk", "attack": "Attack",
                                     "hit": "Hit", "die": "Die", "dead": "Dead" },
                          "scale": 1.0, "collisionRadius": 60 }
  }
}
```

Several packs are loaded by priority (the last one wins) — this allows partial packs.

What is read so far (`assets::ArtPack`, `assets::parseGlb`, `assets::placeModel`): one pack, in `art/` among mm6r's own files beside the program (`mm6r\art\manifest.json`, ADR-0017), and of its entries the decorations' models, `"decor/<ddeclist.bin name>": {"model": ..., "yaw": degrees, "height": map units}`. Such a model stands for the decoration's sprite on an outdoor map: its triangles join the world's mesh as batches of their own pictures, so they are lit, shaded, cast shadows and mirror in the water as the world does; it is scaled alike every way to the height given, else to the height of the sprite's front view, the middle of its box's bottom where the decoration stands, turned as the decoration faces and by the yaw given. The sprite is not drawn nor casts a shadow, but is still what is pointed at. A pack with no manifest is none; a model that does not load leaves the sprite.

The pack's pictures of sprites, `"sprite/<sprites.lod name>": {"picture": ...}`, stand for one picture of a sprite each (one view of one frame): a PNG framed as the original's whole picture, any number of times larger, drawn in the original's place and at its size, with mip levels of its own; the mirrored views mirror it as they do the original. The first tried: the five views of the ship, redrawn sharp by an image generator from the original's views four times enlarged, their white background made transparent and each stretched over what shows of the original's view (scripts beside the generator, outside the repository).

## Images the game makes (a working set)

What the overlay draws itself (the portraits' rings and tubes, the round buttons, the map's mask, the clock's face, moon and the surface maps of its hands) is made once and kept as PNG files in `mm6r-ui/v<n>/` among mm6r's own written files (`mm6r\` beside the program, ADR-0017; beside the program for a build) (`assets::MadeImages`, `AssetCatalog::made()`): later runs only read them, nothing of it is drawn while playing. A file is named by what it depends on, its size included (`_ring_195x255_9.png`), so another screen size makes its own. `n` (`kMadeVersion`) is raised whenever the drawing of one or what it is made from changes, so that old files are not shown. Some are made from the original's pictures (the round buttons), so they stay out of the repository, as the player's data. They are loose working files while the interface is being worked on; once it is settled they are to be packed with the art pack.

## Formats

- Textures: KTX2 + Basis Universal (BC7 on desktop); sources — 16-bit PNG in a separate artists' repository.
- Models: binary glTF 2.0 (`.glb`), meters, Z up (Blender export with rotation), up to 4 bones per vertex, up to 64 bones per model, PBR metal/rough.
- Interface: PNG RGBA, authored for a height of 1080, 9-slice for frames.
- Fonts: TTF → MSDF atlas at build time.

## Tools (`mm6tool`)

| Command | What it does |
| --- | --- |
| `mm6tool inventory <data>` | List of all keys with sizes, frame counts, categories → `inventory.json` + CSV |
| `mm6tool extract <data> <out>` | Export originals to PNG/JSON as reference for artists (locally!) |
| `mm6tool unpack <archive> <out>` | The files of a `.lod`, a save (`.mm6`), a `.snd` or a `.vid` ready to open: decompressed, pictures and sprites as PNG, palettes as ACT, sounds as WAV, videos as SMK (locally!) |
| `mm6tool coverage <data> <artpack>` | Replacement percentage by category, list of missing keys |
| `mm6tool upscale <data> <out> --model <onnx>` | Batch AI upscale of textures as a draft (Real-ESRGAN via ONNX Runtime, optional) |
| `mm6tool validate-pack <artpack>` | Checks manifest, formats, sizes, presence of clips |
| `mm6tool fire-cut <data> <group> <top> <out.png> [<glow>]` | A sprite group's frames over what is left of each once its flame above row `top` is cut (`assets::framesWithoutFlame`), 4 times as large, magenta where nothing filled it: to show the user a cut before making it (locally!) |

**Total Commander plugin** (`tools/totalcmd`, Windows): the same archives open as directories, read only. The build makes `mm6r.wcx64` and `mm6r-totalcmd.zip` in `build/<preset>/tools/totalcmd`; opened in Total Commander, the zip installs itself for `.mm6`. The other extensions (`lod`, `snd`, `vid`) are added in Configuration → Options → Plugins → Packer plugins; without that Ctrl+PgDn opens them. Pictures are BMP of 256 colours there, with the original's own palette: their size is known without unpacking them.

## Art production order

1. World textures (upscale draft → manual polishing → PBR maps). Gives the fastest visible result.
2. Interface and fonts.
3. Item and spell icons, portraits.
4. Decorations and trees (3D, instancing).
5. Monsters and NPCs (3D + animations) — the most expensive, prioritized by frequency of appearance.

## 3D models from sprites

Monsters, NPCs and sprite decorations are modelled after their sprites (ADR-0011): same silhouette, colours, equipment, poses and timing.

1. `mm6tool` exports reference sheets per monster: the five views of a representative frame and the frames of every state with palettes applied (locally).
2. A generative image-to-3D model (Hunyuan3D / TRELLIS class, on a local GPU) builds the mesh and textures; the result is cleaned up and rigged.
3. Animation clips are posed after the sprite frames, with the frame timing of `dsft.bin`.
4. `mm6viewer` compares the model with the sprite at the same camera, direction and frame — the acceptance check.

The generators run outside the build; only their glTF output enters the art pack. The first tried (the ship of Castle Ironfist): Hunyuan3D-2.1 on the local GPU, from the sprite's side view enlarged four times; the turn that makes the model face as the sprite found by matching its outlines against the front, side and back views (the scripts beside the generator, outside the repository).

## References for artists

Exported locally with `mm6tool extract`; artists receive them privately from the project owner, references are not put into the art repository.
