# 05. Rendering

## Foundation

- **bgfx** on top of Vulkan (Windows/Linux), D3D12 (Windows, fallback), Metal (macOS). Backend selection is automatic, overridden with `--renderer`.
- Shaders are bgfx `.sc` in `shaders/`, compiled by `shaderc` at build time (`cmake/shaders.cmake`) for the backends of the build platform: Windows — D3D11/D3D12 (`s_5_0`), Vulkan (SPIR-V), OpenGL (GLSL 120); Linux — Vulkan, OpenGL; macOS — Metal. `shaderc` comes from Conan (`bgfx` with `tools=True` as a build requirement). The binaries are embedded into the executable as C arrays; the renderer picks the variant of the graphics API in use (`render/shader_blob.h`).
- Original world coordinates: right-handed system, Z up, unit = 1 MM "unit" (character height ≈ 192 units — **verify**). Inside the renderer: we convert to meters (scale in `render::kUnitsPerMeter`), keeping Z up.
- The original's 3D view, measured at the entrance of Goblinwatch (`d01`) against the torch positions: 66° across its 4:3 view, 52° vertically; the party looks along the direction stored in the map-entry event, rotations being 2048 units per turn (`assets::kAngleUnitsPerTurn`). `render::Camera` uses the same vertical field of view.
- The original's indoor lighting, fitted to the comparison screenshots of the entrances of `d01` and `d02` (M4; `assets/indoor_lighting.h`, the same formula in `shaders/world/fs_world.sc`): a surface is darkened by a level 0–31, brightness = (31 − level) / 31. The level is the sector darkness × view depth / 550, at most the sector darkness, so near surfaces keep their texture and far ones fade to the sector's darkness; a light lowers it within its radius, to 31 − brightness at the light. The lights are those of the BLV and the decorations with a light radius in `ddeclist.bin` (torches: 256; the BLV lights at the same places have radius 64 and alone do not light the walls as the original does). The 32 lights nearest to the camera in the sectors drawn are used. Sprites take one brightness, that of the middle of their picture; frames with flag 0x2 (burning torches, fires, crystals, all with a glow radius) stay at full brightness. Measured: brightness ratio to the original 0.9–1.4 in the regions compared, against up to 10 without lighting.
- The original's outdoor lighting, fitted to screenshots of one view at New Sorpigal's gate taken every 15 minutes through dusk and dawn and every hour by day (`assets/outdoor_lighting.h`): the whole map takes one darkness level by the hour, with no darkening by distance. By day, 5:00 to 21:00, the level follows the sun, 20 (1 - sin(pi (h - 5) / 16)): brightness 0.37 at sunrise and sunset, full at 13:00, matching every daytime screenshot within about 0.03. At night, 21:00 to 5:00, the level jumps to 28 (0.08 far away) and the party carries a light (radius taken as 1000) that keeps what is near it bright. The sky is the same cloud texture and keeps its own curve: full all day, dimming from 20:00 to 0.37 at sunset, 0.1 at night, brightening from 0.43 at 5:00 to full by 5:40. The world shader takes the uniform level through `IndoorLighting::uniformDarkness`; mm6viewer has an hour slider and `--hour=H`.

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
  - State in M4: `assets::buildOutdoorMesh` makes one quad per terrain cell between its four corners (z = height × 32), textured once across with the cell's tile (u west→east, v north→south), and the faces of the building models as for indoor faces; everything goes through the same `WorldMesh` and `render::IndoorScene` as indoor maps, in sector 0 with no darkening. No chunks or LOD yet: the whole map is ~40 000 triangles. Behind the world (`render::OutdoorBackground`, one screen-covering pass drawn first without depth; the world view draws in submission order) the view ray of each pixel meets an endless cloud plane above the camera, textured with the map's sky and drifting across its cloud bands (the direction found from the texture), or an endless sea at height 0 (the height of water cells), one water texture per 512 units as on the terrain, so that sea and sky meet at the horizon beyond the map's edge as in the original. Water cells are drawn in an under layer; a shore tile (`TileDesc::kOverWater`, the `wtrdr*` tiles) gets the water of its tile set under it, and its palette index 0 — the light blue of its picture — is transparent; batches are drawn in layer order with the depth test less-or-equal, so the shore wins over the water at the same height. Water moves its texture across its wave crests, on the terrain and in the sea alike. Terrain is pushed back in depth by 0.1 % of its distance in the vertex shader, so that model faces lying on the ground win, as when the original draws them after the terrain. Faces with attribute 0x2000 (`kInvisible`: event triggers stepped on, such as the plate on the bridge to the Abandoned Temple, and invisible walls), indoors and outdoors, are not drawn; mm6viewer can show them in see-through red. In the original the Perception skill reveals them. Trees, flowers and other decorations of the ODM and the monsters of the DDM are sprite billboards as indoors (`assets::buildOutdoorSprites`), not darkened.
- **Indoor (BLV):** face polygons → triangulation → per-sector meshes. Portals are used for portal culling — cheap and precise for maps like these.
  - State in M3: `assets::buildIndoorMesh` makes one batch per texture (triangle fans of the faces, texture coordinates = (face u, v + face extra delta) / texture size, doors that start open moved to their open place); portals are skipped. `render::IndoorScene` uploads the batches and draws them in view 0 with the original textures, point sampled, with their own mip levels; a texture that starts an animation of `dtft.bin` switches frames by the time since the map was opened (`assets::animationFrameAt`). Every batch groups its triangles by sector (`assets::SectorRange`). Portal culling (`render/portal_visibility.h`): the camera sector is the one whose box holds the camera and whose floor polygon right under it is highest (`render::findSector`; it finds 2171 of the 2181 spawn points of all maps); from it the portals are followed while each one projects inside the screen rectangle of the portals before it, the rectangle narrowing on the way (`render::visibleSectors`); a camera in no sector draws every sector. Both sides of faces are drawn. Geometry stays in map units. `render::Camera` is a free camera in map coordinates: right-handed, Z up, yaw 0 along +x.
- **Doors and moving faces:** separate dynamic meshes, transform from `game`.

## Objects

- No 3D model yet: billboard with a sprite, frame chosen by angle to the camera (8 directions), as in the original.
  - State in M3: `assets::buildIndoorSprites` places the decorations of the BLV (through `ddeclist.bin`, markers left out) and the monsters of the DLV (standing pose through `dmonlist.bin`). `render::SpriteBillboards` draws each as an upright rectangle turned to the camera around Z, its bottom edge at the placement, the image size × frame scale map units, mirrored when the frame says so; the view comes from the angle between the object's facing and the camera (`assets::spriteView`), the frame from the time (`assets::spriteImage`). Sprites of sectors not seen through the portals are skipped. `mm6viewer <dir> maps <name> x y z yaw` opens a map at a given camera, for comparison screenshots.
- glTF model available: skeletal animation (GPU skinning, up to 4 bones per vertex), clip chosen by monster state (`idle`, `walk`, `attack`, `hit`, `die`, `dead`).
- Trees and decorations: instancing.

## Materials

`assets` provides `MaterialDesc { albedo, normal, orm, emissive, flags }`. For an original texture only albedo + flags (transparency, animation from `dtft.bin`) are filled in. There is one shader; flag branches are handled via variants (permutations), not an `if` in the pixel shader.

## Debugging

The ImGui layer (`render::ImGuiLayer`) is our own bgfx backend: it draws ImGui's lists in view 1 over the world, honours ImGui's texture requests (font atlas) and takes input as platform events (`render/imgui_input.h`). Fonts and spacing follow the monitor's display scale (`platform::Window::displayScale`). ImGui overlay in the debug build: wireframe, sector and face numbers, BSP, portals, collisions, light sources, frame statistics. `tools/mm6viewer` opens a map without game logic; its map overlay switches portal culling, textures, the face wireframe, lighting, portal outlines (drawn through walls), sector numbers, sprites, spawn points (kind and index as stored) and invisible faces, and shows the camera sector, the sectors drawn, draw calls and triangles.

## Performance (1.0 target)

60 FPS @ 2560×1440 on a GTX 1660; budget: < 2000 draw calls, < 3 ms CPU for frame assembly.
