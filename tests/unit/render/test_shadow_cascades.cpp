#include "mm6r/render/shadow_cascades.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>
#include <glm/vec4.hpp>

#include <cmath>

using mm6r::Vec3;
using mm6r::render::kShadowCascades;
using mm6r::render::kShadowReach;
using mm6r::render::ShadowCascade;
using mm6r::render::shadowCascades;

namespace {

const Vec3 kLow(-32768.0f, -32768.0f, 0.0f);
const Vec3 kHigh(32768.0f, 32768.0f, 8000.0f);
constexpr int kResolution = 2048;

glm::vec4 clip(const ShadowCascade& cascade, Vec3 at) {
    return cascade.projection * cascade.view * glm::vec4(at, 1.0f);
}

bool inside(const ShadowCascade& cascade, Vec3 at, bool homogeneousDepth) {
    const auto p = clip(cascade, at);
    const float lowDepth = homogeneousDepth ? -1.0f : 0.0f;
    return std::abs(p.x) <= 1.0f && std::abs(p.y) <= 1.0f && p.z >= lowDepth && p.z <= 1.0f;
}

} // namespace

TEST_CASE("shadowCascades: squares round the eye, each larger and coarser, the world within their depth") {
    const Vec3 eye(1000.0f, -2000.0f, 300.0f);
    const Vec3 light = glm::normalize(Vec3(0.3f, -0.4f, 0.8f));
    for (const bool homogeneous : {false, true}) {
        const auto cascades =
            shadowCascades(eye, Vec3(0.0f, 1.0f, 0.0f), light, kLow, kHigh, kResolution, homogeneous);
        for (std::size_t i = 0; i < kShadowCascades; ++i) {
            const auto& cascade = cascades[i];
            CHECK(cascade.texel == doctest::Approx(2.0f * kShadowReach[i] / kResolution));
            // Ahead of the eye by half its reach.
            CHECK(cascade.centre.y == doctest::Approx(eye.y + (kShadowReach[i] * 0.5f)));
            CHECK(inside(cascade, eye, homogeneous));
            // The world's top and bottom on the light's way through the square's
            // middle are within its depth.
            const auto onWay = [&](float z) {
                return cascade.centre + (light * ((z - cascade.centre.z) / light.z));
            };
            CHECK(inside(cascade, onWay(kHigh.z), homogeneous));
            CHECK(inside(cascade, onWay(kLow.z), homogeneous));
            // A point a little beyond its reach is not.
            const Vec3 beyond = cascade.centre + Vec3(kShadowReach[i] * 1.6f, 0.0f, 0.0f);
            CHECK_FALSE(inside(cascade, beyond, homogeneous));
            if (i > 0) {
                CHECK(cascade.texel > cascades[i - 1].texel);
            }
        }
        // Nearer the light, less deep: the depth grows away from the light.
        const auto& first = cascades[0];
        CHECK(clip(first, eye + (light * 100.0f)).z < clip(first, eye).z);
    }
}

TEST_CASE("shadowCascades: the squares move by whole texels, so the shadows do not shimmer") {
    const Vec3 light = glm::normalize(Vec3(-0.5f, 0.2f, 0.7f));
    const Vec3 forward(1.0f, 0.0f, 0.0f);
    const auto at = shadowCascades(Vec3(0.0f), forward, light, kLow, kHigh, kResolution, false);
    const auto moved =
        shadowCascades(Vec3(0.3f, 0.2f, 0.0f), forward, light, kLow, kHigh, kResolution, false);
    for (std::size_t i = 0; i < kShadowCascades; ++i) {
        // A fixed point of the world lands at the same place of the texture,
        // or a whole texel away.
        const Vec3 point(150.0f, -70.0f, 40.0f);
        const float a = clip(at[i], point).x;
        const float b = clip(moved[i], point).x;
        const float texels = (a - b) * kResolution / 2.0f;
        CHECK(std::abs(texels - std::round(texels)) < 1.0e-2f);
    }
}

TEST_CASE("shadowCascades: a light straight above does not break the view") {
    const auto cascades = shadowCascades(Vec3(0.0f), Vec3(0.0f, 1.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f), kLow,
                                         kHigh, kResolution, false);
    const auto p = clip(cascades[0], Vec3(10.0f, 600.0f, 0.0f));
    CHECK(std::isfinite(p.x));
    CHECK(std::isfinite(p.y));
    CHECK(inside(cascades[0], Vec3(10.0f, 600.0f, 0.0f), false));
}
