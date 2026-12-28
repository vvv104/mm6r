#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/texture_frames.h"

#include <algorithm>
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
// darkness of its sector (indoor_lighting.h); then, for an indoor face, the
// normal of its plane and its sector counted from 1: a light of a sector's
// list lights it only in its own sector and in front of its plane (read
// from the exe, 0x493a90); a normal of 0 and sector 0 take every light.
struct WorldVertex {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
    float darkness = 0.0f;
    float nx = 0.0f;
    float ny = 0.0f;
    float nz = 0.0f;
    float sector = 0.0f;
    // The face's texture coordinates from the least to the most: smoothed,
    // the texture is not taken past them, so that a face that ends where its
    // texture does shows no line of the texture's other edge (05-rendering.md).
    // Least above most (the water, a billboard): not kept to.
    float uMin = 1.0f;
    float vMin = 1.0f;
    float uMax = 0.0f;
    float vMax = 0.0f;
};

// The range of the texture coordinates of `corners` (u, v of each) set on
// `vertex` (WorldVertex::uMin and the rest).
template <typename Corners>
void keepTextureRange(WorldVertex& vertex, const Corners& corners) {
    vertex.uMin = vertex.vMin = 1e30f;
    vertex.uMax = vertex.vMax = -1e30f;
    for (const auto& corner : corners) {
        vertex.uMin = std::min(vertex.uMin, corner.u);
        vertex.vMin = std::min(vertex.vMin, corner.v);
        vertex.uMax = std::max(vertex.uMax, corner.u);
        vertex.vMax = std::max(vertex.vMax, corner.v);
    }
}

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
    // Still water's: the texture its bottom is drawn of under the water
    // (assets::markStillWater); empty: its own.
    std::string bottom;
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

// A vertex of another face lying on an edge of a face (a T-junction of the
// map): drawn as one more corner of the face, so that no crack opens there.
struct EdgePoint {
    u32 after = 0;      // on the edge from the face's corner `after` to the next
    u16 vertex = 0;     // the map's vertex
    float along = 0.0f; // how far along that edge, 0 to 1
};

struct WorldMesh {
    std::vector<MeshBatch> batches;       // sorted by layer, then texture name
    std::vector<Vec3> portalLines;        // outlines of the portals: pairs of points
    std::vector<Vec3> invisibleTriangles; // the invisible faces, three points per triangle (debugging)
    std::vector<FaceVertices> faces;      // per face of an indoor map (buildIndoorMesh)
    std::vector<std::vector<EdgePoint>> edgePoints; // per face of an indoor map, drawn as its corners
    Vec3 boundsMin{0.0f};
    Vec3 boundsMax{0.0f};
};

// Size in pixels of a texture of bitmaps.lod; nullopt if it does not exist.
using TextureSizeLookup = std::function<std::optional<IVec2>(std::string_view)>;

// Per face of `map` with its vertices at `positions`: the vertices of the
// other drawn faces lying on its edges (within 1.5 units, the map's
// coordinates being whole), each where a face of its own runs on along that
// edge, in the order of the face's outline; the faces and vertices of the
// doors of `doors` (may be null) left out, since they move.
[[nodiscard]] std::vector<std::vector<EdgePoint>>
edgePoints(const data::BlvMap& map, std::span<const Vec3> positions, const data::DlvMap* doors);

// Builds the static mesh of an indoor map. Faces are convex polygons and are
// split into triangle fans and outlined; a face with edge points (edgePoints)
// takes them as corners and is split into a fan about its middle, so that
// every piece of its outline is an edge of a triangle. Skipped: portals (only outlined in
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
// their plane; the doors of `doors` (may be null) left out of the edge points.
// `known` (may be null): the edge points found before (`WorldMesh::edgePoints`
// of a mesh of the same map), taken as they are, since neither the doors nor
// the textures change them; found anew if not one a face.
WorldMesh buildIndoorMesh(const data::BlvMap& map, std::span<const Vec3> positions,
                          const TextureSizeLookup& textureSize,
                          const data::TextureFrameTable* animations = nullptr,
                          std::span<const TextureShift> planar = {}, const data::DlvMap* doors = nullptr,
                          const std::vector<std::vector<EdgePoint>>* known = nullptr);

// Moves the corners of `faces` of `mesh`, built by buildIndoorMesh from
// `map`, to `positions`, mapping their textures as buildIndoorMesh does with
// `planar`; returns the batches whose vertices changed, each once. Much
// cheaper than building the mesh again while doors move.
std::vector<std::size_t> moveIndoorFaces(WorldMesh& mesh, const data::BlvMap& map,
                                         std::span<const Vec3> positions, std::span<const std::size_t> faces,
                                         std::span<const TextureShift> planar,
                                         const TextureSizeLookup& textureSize);

} // namespace mm6r::assets
