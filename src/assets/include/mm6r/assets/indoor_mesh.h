#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/texture_frames.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::assets {

// Vertex of the world mesh: position in map units (x, y on the ground, z
// up, as in the original), texture coordinates in texture sizes and the
// darkness of its sector (indoor_lighting.h).
struct WorldVertex {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
    float darkness = 0.0f;
};

// The triangle and outline indices of a batch that belong to one sector.
struct SectorRange {
    u16 sector = 0;
    u32 firstIndex = 0;
    u32 indexCount = 0;
    u32 firstLine = 0; // into MeshBatch::lines
    u32 lineCount = 0;
};

// Triangles of one texture. When the texture starts an animation of
// dtft.bin, `animation` holds its frames and the batch shows them in turn
// (frames whose texture does not exist are dropped); otherwise it is empty.
// Indices and lines are grouped by the sector of their face, in ascending
// sector order, one SectorRange per group. Batches of a lower layer are drawn
// first (water under shores); with `colorKey`, palette index 0 of the
// texture is transparent; water batches move their texture.
struct MeshBatch {
    static constexpr u8 kUnderLayer = 0;
    static constexpr u8 kMainLayer = 1;

    std::string texture;
    u8 layer = kMainLayer;
    bool colorKey = false;
    bool water = false;   // its texture flows (IndoorDrawOptions::waterFlow)
    bool terrain = false; // yields to faces lying on it (drawn a little farther)
    std::vector<data::TextureFrame> animation;
    std::vector<WorldVertex> vertices;
    std::vector<u32> indices; // triangles
    std::vector<u32> lines;   // face outlines: pairs of vertex indices
    std::vector<SectorRange> sectors;
};

// Frame time units per second, assumed for dtft.bin and dsft.bin alike
// (open-questions.md).
inline constexpr double kFrameTimeUnitsPerSecond = 16.0;

// Index into `animation` (a batch's frames) of the frame shown `seconds` after the map
// was loaded; 0 for an empty animation.
[[nodiscard]] std::size_t animationFrameAt(std::span<const data::TextureFrame> animation, double seconds);

// Where the corners of one face of the map lie in a WorldMesh: `count`
// vertices from `first` in batch `batch`; kNotDrawn for faces not drawn.
struct FaceVertices {
    static constexpr u32 kNotDrawn = 0xFFFFFFFF;
    u32 batch = kNotDrawn;
    u32 first = 0;
    u32 count = 0;
};

struct WorldMesh {
    std::vector<MeshBatch> batches;       // sorted by layer, then texture name
    std::vector<Vec3> portalLines;        // outlines of the portals: pairs of points
    std::vector<Vec3> invisibleTriangles; // the invisible faces, three points per triangle (debugging)
    std::vector<FaceVertices> faces;      // per face of an indoor map (buildIndoorMesh)
    Vec3 boundsMin{0.0f};
    Vec3 boundsMax{0.0f};
};

// Size in pixels of a texture of bitmaps.lod; nullopt if it does not exist.
using TextureSizeLookup = std::function<std::optional<IVec2>(std::string_view)>;

// Builds the static mesh of an indoor map. Faces are convex polygons and are
// split into triangle fans and outlined. Skipped: portals (only outlined in
// `portalLines`), invisible faces (BlvFace::kInvisible; kept in `invisibleTriangles`), faces with fewer than
// 3 vertices and faces whose texture does not exist. Texture coordinates are (face u, v + face extra delta u,
// v) / texture size; the darkness is that of the face's sector. Doors that start open (state 2 in `state`)
// move their vertices by direction x move length (open-questions.md). Batches whose texture starts an
// animation of `animations` get its frames. `state` and `animations` may be null.
WorldMesh buildIndoorMesh(const data::BlvMap& map, const data::DlvMap* state,
                          const TextureSizeLookup& textureSize,
                          const data::TextureFrameTable* animations = nullptr);

// A face moved by a door whose texture follows its plane rather than its
// vertices (08-gameplay-systems.md): its coordinates are those its stored
// vertices map to, taken at its vertices minus `shift`; a zero shift keeps the
// texture still while the face shrinks or grows, the door's shift carries the
// texture with it.
struct TextureShift {
    std::size_t face = 0;
    Vec3 shift{0.0f};
};

// The same mesh with the map's vertices at `positions` (one per vertex of
// `map`; doors where game::Doors has them), the faces in `planar` mapped by
// their plane.
WorldMesh buildIndoorMesh(const data::BlvMap& map, std::span<const Vec3> positions,
                          const TextureSizeLookup& textureSize,
                          const data::TextureFrameTable* animations = nullptr,
                          std::span<const TextureShift> planar = {});

// Moves the corners of `faces` of `mesh`, built by buildIndoorMesh from
// `map`, to `positions`, mapping their textures as buildIndoorMesh does with
// `planar`; returns the batches whose vertices changed, each once. Much
// cheaper than building the mesh again while doors move.
std::vector<std::size_t> moveIndoorFaces(WorldMesh& mesh, const data::BlvMap& map,
                                         std::span<const Vec3> positions, std::span<const std::size_t> faces,
                                         std::span<const TextureShift> planar,
                                         const TextureSizeLookup& textureSize);

} // namespace mm6r::assets
