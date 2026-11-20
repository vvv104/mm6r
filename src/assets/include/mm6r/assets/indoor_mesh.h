#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/data/dlv.h"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::assets {

// Vertex of the world mesh: position in map units (x, y on the ground, z
// up, as in the original) and texture coordinates in texture sizes.
struct WorldVertex {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
};

// Triangles of one texture.
struct MeshBatch {
    std::string texture;
    std::vector<WorldVertex> vertices;
    std::vector<u32> indices;
};

struct IndoorMesh {
    std::vector<MeshBatch> batches; // sorted by texture name
    Vec3 boundsMin{0.0f};
    Vec3 boundsMax{0.0f};
};

// Size in pixels of a texture of bitmaps.lod; nullopt if it does not exist.
using TextureSizeLookup = std::function<std::optional<IVec2>(std::string_view)>;

// Builds the static mesh of an indoor map. Faces are convex polygons and are
// split into triangle fans. Skipped: portals, faces with fewer than 3
// vertices and faces whose texture does not exist. Texture coordinates are
// (face u, v + face extra delta u, v) / texture size. Doors that start open
// (state 2 in `state`) move their vertices by direction x move length
// (open-questions.md). `state` may be null.
IndoorMesh buildIndoorMesh(const data::BlvMap& map, const data::DlvMap* state,
                           const TextureSizeLookup& textureSize);

} // namespace mm6r::assets
