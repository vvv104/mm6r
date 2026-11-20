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
| `mm6tool coverage <data> <artpack>` | Replacement percentage by category, list of missing keys |
| `mm6tool upscale <data> <out> --model <onnx>` | Batch AI upscale of textures as a draft (Real-ESRGAN via ONNX Runtime, optional) |
| `mm6tool validate-pack <artpack>` | Checks manifest, formats, sizes, presence of clips |

## Art production order

1. World textures (upscale draft → manual polishing → PBR maps). Gives the fastest visible result.
2. Interface and fonts.
3. Item and spell icons, portraits.
4. Decorations and trees (3D, instancing).
5. Monsters and NPCs (3D + animations) — the most expensive, prioritized by frequency of appearance.

## References for artists

Exported locally with `mm6tool extract`; artists receive them privately from the project owner, references are not put into the art repository.
