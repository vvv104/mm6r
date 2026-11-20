# 05. Rendering

## Foundation

- **bgfx** on top of Vulkan (Windows/Linux), D3D12 (Windows, fallback), Metal (macOS). Backend selection is automatic, overridden with `--renderer`.
- Shaders are bgfx `.sc`, compiled by `shaderc` at build time for all backends.
- Original world coordinates: right-handed system, Z up, unit = 1 MM "unit" (character height ≈ 192 units — **verify**). Inside the renderer: we convert to meters (scale in `render::kUnitsPerMeter`), keeping Z up.

## Implementation stages

1. **Original look** (M3–M4): map geometry with original textures, sprites as billboards with 8 directions, no lighting beyond the original (vertex/face lighting from data). The goal is to verify loading, not beauty.
2. **Modern pipeline** (M10–M11):
   - Forward+ with clustered lighting (point lights from BLV, torches, spells, sun/moon outdoors).
   - PBR (metal/rough), normal maps, AO.
   - Shadows: cascaded for the sun, cube maps for the nearest N point lights.
   - Sky: procedural + day/night cycle driven by `game::Clock`.
   - Fog and water (animated normals, sky reflection).
   - Post: HDR → tone mapping (ACES), FXAA/SMAA, bloom, gamma.
   - Render scale for weak GPUs.

## World geometry

- **Outdoor (ODM):** terrain → 128×128 grid with 16×16 chunks, distance-based LOD; tiles — a texture array with mask-based transitions. Building BSP models → static meshes with materials.
- **Indoor (BLV):** face polygons → triangulation → per-sector meshes. Portals are used for portal culling — cheap and precise for maps like these.
- **Doors and moving faces:** separate dynamic meshes, transform from `game`.

## Objects

- No 3D model yet: billboard with a sprite, frame chosen by angle to the camera (8 directions), as in the original.
- glTF model available: skeletal animation (GPU skinning, up to 4 bones per vertex), clip chosen by monster state (`idle`, `walk`, `attack`, `hit`, `die`, `dead`).
- Trees and decorations: instancing.

## Materials

`assets` provides `MaterialDesc { albedo, normal, orm, emissive, flags }`. For an original texture only albedo + flags (transparency, animation from `dtft.bin`) are filled in. There is one shader; flag branches are handled via variants (permutations), not an `if` in the pixel shader.

## Debugging

ImGui overlay in the debug build: wireframe, sector and face numbers, BSP, portals, collisions, light sources, frame statistics. `tools/mm6viewer` opens a map without game logic.

## Performance (1.0 target)

60 FPS @ 2560×1440 on a GTX 1660; budget: < 2000 draw calls, < 3 ms CPU for frame assembly.
