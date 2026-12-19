#pragma once

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace mm6r::assets {

// A model of the art pack (07-asset-pipeline.md): binary glTF 2.0, its
// triangles in parts of one picture each, turned from glTF's y up to the
// map's z up (x stays, glTF's -z becomes y), the nodes' transforms applied.
struct ModelPart {
    std::vector<Vec3> positions;
    std::vector<Vec3> normals; // one for each position
    std::vector<Vec2> uvs;     // one for each position; v down the picture
    std::vector<u32> indices;  // triangles
    core::Image picture;       // the base colour's; empty: plain `colour`
    Vec4 colour{1.0f};         // the base colour's factor
};

struct Model {
    std::vector<ModelPart> parts;
    Vec3 low{0.0f}; // the box it fills
    Vec3 high{0.0f};
};

// The model of a .glb file's bytes; an error naming `source` if they are not
// one, or hold no triangles.
[[nodiscard]] core::Result<Model> parseGlb(std::span<const std::byte> bytes, std::string_view source);

// The model as batches of the world's mesh: turned by `yaw` (radians, about
// z, counter-clockwise), scaled alike every way so that it is `height` tall,
// the middle of its box's bottom at `at`. The texture of part n is named
// `name` + "#n", its picture in `pictures`, a plain colour a 1×1 picture.
struct PlacedModel {
    std::vector<MeshBatch> batches;
    std::vector<core::Image> pictures; // one for each batch
};
[[nodiscard]] PlacedModel placeModel(const Model& model, std::string_view name, Vec3 at, float yaw,
                                     float height);

} // namespace mm6r::assets
