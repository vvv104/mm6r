#include "mm6r/assets/texture_seams.h"

#include <doctest/doctest.h>

#include <array>
#include <functional>
#include <map>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

using mm6r::assets::findTextureSeams;
using mm6r::assets::heldAxes;
using mm6r::assets::MeshBatch;
using mm6r::assets::WorldMesh;
using mm6r::assets::WorldVertex;
using mm6r::core::Image;
using mm6r::core::Rgba8;

namespace {

WorldVertex ranged(float uMin, float vMin, float uMax, float vMax) {
    WorldVertex vertex;
    vertex.uMin = uMin;
    vertex.vMin = vMin;
    vertex.uMax = uMax;
    vertex.vMax = vMax;
    return vertex;
}

Image filled(std::uint8_t grey) {
    Image image(8, 8);
    for (auto& pixel : image.pixels()) {
        pixel = Rgba8{.r = grey, .g = grey, .b = grey, .a = 255};
    }
    return image;
}

// Grey with a white first column: its left edge unlike its right.
Image edged() {
    Image image = filled(128);
    for (mm6r::u32 y = 0; y < image.height(); ++y) {
        image.at(0, y) = Rgba8{.r = 255, .g = 255, .b = 255, .a = 255};
    }
    return image;
}

// A unit square face of `texture` from x `x` along the x axis (u along x,
// v along y, one copy), its far side turned up by `fold` (z of its far
// corners); with or without its range.
void addSquare(WorldMesh& mesh, const std::string& texture, float x, float fold, bool range) {
    MeshBatch batch;
    batch.texture = texture;
    const std::array<std::array<float, 5>, 4> corners{{
        {x, 0.0f, 0.0f, 0.0f, 0.0f},
        {x + 1.0f, 0.0f, fold, 1.0f, 0.0f},
        {x + 1.0f, 1.0f, fold, 1.0f, 1.0f},
        {x, 1.0f, 0.0f, 0.0f, 1.0f},
    }};
    for (const auto& c : corners) {
        WorldVertex vertex = range ? ranged(0.0f, 0.0f, 1.0f, 1.0f) : WorldVertex{};
        vertex.x = c[0] * 128.0f;
        vertex.y = c[1] * 128.0f;
        vertex.z = c[2] * 128.0f;
        vertex.u = c[3];
        vertex.v = c[4];
        batch.vertices.push_back(vertex);
    }
    batch.indices = {0, 1, 2, 0, 2, 3};
    mesh.batches.push_back(std::move(batch));
}

struct Textures {
    std::map<std::string, std::vector<Image>, std::less<>> levels;

    std::span<const Image> operator()(std::string_view name) const {
        const auto found = levels.find(name);
        return found == levels.end() ? std::span<const Image>{} : std::span<const Image>(found->second);
    }
};

Textures textures() {
    Textures out;
    out.levels["edged"] = {edged()};
    out.levels["plain"] = {filled(128)};
    return out;
}

} // namespace

TEST_CASE("heldAxes: held along an axis over which the face lies within one copy of its texture") {
    const auto both = heldAxes(ranged(0.0f, 0.2f, 1.0f, 0.8f));
    CHECK(both.u);
    CHECK(both.v);
    const auto acrossV = heldAxes(ranged(0.0f, 0.0f, 2.0f, 1.0f));
    CHECK_FALSE(acrossV.u);
    CHECK(acrossV.v);
    const auto second = heldAxes(ranged(1.0f, -1.0f, 2.0f, -0.5f));
    CHECK(second.u);
    CHECK(second.v);
    const auto none = heldAxes(WorldVertex{});
    CHECK_FALSE(none.u);
    CHECK_FALSE(none.v);
}

TEST_CASE("findTextureSeams finds the other edge of a repeated texture drawn along an edge") {
    const auto lookup = textures();
    WorldMesh held;
    addSquare(held, "edged", 0.0f, 0.0f, true);
    addSquare(held, "plain", 1.0f, 0.0f, false);
    CHECK(findTextureSeams(held, std::cref(lookup)).empty());

    // Repeated, its white first column shows at its right edge, beside the
    // plain grey: a line neither face's own.
    WorldMesh repeated;
    addSquare(repeated, "edged", 0.0f, 0.0f, false);
    addSquare(repeated, "plain", 1.0f, 0.0f, false);
    const auto seams = findTextureSeams(repeated, std::cref(lookup));
    REQUIRE(seams.size() == 1);
    CHECK(seams[0].texture == "edged");
    CHECK(seams[0].at.x == doctest::Approx(128.0f));
    CHECK(seams[0].contrast > 0.12f);

    // A corner, not a line on a plane: not looked at.
    WorldMesh corner;
    addSquare(corner, "edged", 0.0f, 0.0f, false);
    addSquare(corner, "plain", 1.0f, 1.0f, false);
    CHECK(findTextureSeams(corner, std::cref(lookup)).empty());
}
