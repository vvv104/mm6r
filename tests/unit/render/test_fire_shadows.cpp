#include "mm6r/render/fire_shadows.h"

#include <doctest/doctest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

using mm6r::Vec2;
using mm6r::Vec3;
using mm6r::render::fireShadowPlace;
using mm6r::render::FireShadows;
using mm6r::render::fireShadowSideAngle;
using mm6r::render::kFireShadowSides;
using mm6r::render::kShadowedFires;

namespace {

// Where a side's view, drawn as FireShadows draws it (looking along the side's
// way with its up, through a perspective of the side's angle), puts `seen` in
// the side's square of the atlas.
Vec2 drawnAt(std::size_t fire, std::size_t side, Vec3 seen, bool fromBottom) {
    constexpr std::array<Vec3, kFireShadowSides> kForward{
        {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}};
    constexpr std::array<Vec3, kFireShadowSides> kUp{
        {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {1, 0, 0}, {1, 0, 0}}};
    const glm::mat4 eye = glm::lookAtRH(Vec3(0.0f), kForward[side], kUp[side]);
    const glm::mat4 projection = glm::perspectiveRH_ZO(fireShadowSideAngle(), 1.0f, 6.0f, 1000.0f);
    const glm::vec4 clip = projection * eye * glm::vec4(seen, 1.0f);
    const Vec2 ndc = Vec2(clip) / clip.w;
    const float across = 1.0f / static_cast<float>(kFireShadowSides);
    const float down = 1.0f / static_cast<float>(kShadowedFires);
    const float row = fromBottom ? static_cast<float>(kShadowedFires - 1 - fire) : static_cast<float>(fire);
    const float flip = fromBottom ? 1.0f : -1.0f;
    return {(static_cast<float>(side) + 0.5f + (0.5f * ndc.x)) * across,
            (row + 0.5f + (0.5f * flip * ndc.y)) * down};
}

} // namespace

TEST_CASE("render: a side of a fire's shadows sees a little more than its 90 degrees") {
    const float margin = 2.0f * 8.0f / static_cast<float>(FireShadows::kSide);
    CHECK(fireShadowSideAngle() == doctest::Approx(2.0f * std::atan(1.0f + margin)));
}

TEST_CASE("render: fireShadowPlace finds a point where its side of the cube was drawn") {
    // Points round the fire on every side, near its edges and corners too.
    constexpr std::array<Vec3, 12> kSeen{{{100, 3, -7},
                                          {-50, 20, 30},
                                          {5, 80, -60},
                                          {-9, -70, 69},
                                          {40, -30, 90},
                                          {-35, 10, -36},
                                          {64, 63.5f, 0.5f},
                                          {-1, 1, 1.01f},
                                          {300, -299, 298},
                                          {0.2f, -0.3f, -0.9f},
                                          {-12, 11.9f, -2},
                                          {7, -2, -6.99f}}};
    for (const bool fromBottom : {false, true}) {
        for (const std::size_t fire : {std::size_t{0}, std::size_t{5}, kShadowedFires - 1}) {
            for (const Vec3& seen : kSeen) {
                CAPTURE(seen.x);
                CAPTURE(seen.y);
                CAPTURE(seen.z);
                const auto place = fireShadowPlace(fire, seen, fromBottom);
                const Vec3 size = glm::abs(seen);
                const float most = std::max({size.x, size.y, size.z});
                // The side of the largest coordinate: +x, -x, +y, -y, +z, -z.
                const std::size_t axis = size.x == most ? 0 : (size.y == most ? 1 : 2);
                CHECK(place.side == (2 * axis) + (seen[static_cast<int>(axis)] >= 0.0f ? 0 : 1));
                const Vec2 drawn = drawnAt(fire, place.side, seen, fromBottom);
                CHECK(place.at.x == doctest::Approx(drawn.x).epsilon(1e-5));
                CHECK(place.at.y == doctest::Approx(drawn.y).epsilon(1e-5));
            }
        }
    }
}
