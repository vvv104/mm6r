#pragma once

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/core/image.h"
#include "mm6r/core/types.h"

#include <cstddef>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::assets {

// Whether the world shader (shaders/world/fs_world.sc) takes a face's
// texture held at its edges across u (`u`) and across v (`v`): along an axis
// over which the face's range of texture coordinates (WorldVertex::uMin and
// the rest) lies within one copy of the texture; else repeated. No range
// (least above most): repeated both ways. The shader has the same rule.
struct HeldAxes {
    bool u = false;
    bool v = false;
};
[[nodiscard]] HeldAxes heldAxes(const WorldVertex& vertex) noexcept;

// A thin line along the edge between two faces lying nearly in one plane:
// the colour drawn by the edge, smoothed as the world shader samples it, at
// mip level `level`, lies outside the colours of both faces' own texels by
// the edge (within each face's range of its texture) by `contrast` of
// brightness (0 to 1): a colour of neither face there, such as the texture's
// other edge. `at` is the point on the edge.
struct TextureSeam {
    std::string texture; // of the face it is drawn on
    Vec3 at{0.0f};
    std::size_t level = 0;
    float contrast = 0.0f;
};

struct SeamSearch {
    float flatness = 10.0f; // the most degrees between the two faces' planes
    std::size_t levels = 5; // mip levels looked at, from 0
    float contrast = 0.12f; // the least brightness outside both faces' colours
};

// The mip levels of a texture as the GPU gets them (AssetCatalog::textureLevels),
// level 0 first; empty for none.
using TextureLevelsLookup = std::function<std::span<const core::Image>(std::string_view texture)>;

// The seams of `mesh`, at most one an edge (the strongest), by sampling each
// face beside every edge it shares with another face nearly in its plane (a
// tenth of a texel in, square to the edge, at a few points along it and at
// each level), as the world shader does (kept inside the face's range by
// half a texel of the level, heldAxes, bilinear), against the strip of each
// face's own texels by the edge (up to a texel and a half in). Water batches
// and transparent texels are left out. A test of the shader's rule over the
// real maps (05-rendering.md).
[[nodiscard]] std::vector<TextureSeam>
findTextureSeams(const WorldMesh& mesh, const TextureLevelsLookup& levels, const SeamSearch& search = {});

} // namespace mm6r::assets
