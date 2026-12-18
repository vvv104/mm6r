#pragma once

#include "mm6r/core/types.h"

#include <glm/mat4x4.hpp>

#include <array>
#include <cstddef>

namespace mm6r::render {

// The shadows of the sun and the moon outdoors (05-rendering.md): the depth
// of what the light meets first, seen from the light in a few squares round
// the eye, each larger and coarser than the one before (cascades), so that
// the shadows near the party are sharp and those far away still there.
inline constexpr std::size_t kShadowCascades = 4;
// Half the side of each square, map units.
inline constexpr std::array<float, kShadowCascades> kShadowReach{1200.0f, 4000.0f, 12000.0f, 36000.0f};

// One square: the light's view and its orthographic projection (depth by
// the graphics API's convention), the size of a texel in map units, and the
// middle of the square in the world.
struct ShadowCascade {
    glm::mat4 view{1.0f};
    glm::mat4 projection{1.0f};
    float texel = 0.0f;
    Vec3 centre{0.0f};
};

// The squares for an eye at `eye` looking along `forward`, lit from
// `towardsLight` (a unit vector to the light, above the horizon), each
// `resolution` texels a side, in a world within `low` and `high`: each
// square's middle lies ahead of the eye by half its reach, moved to a whole
// texel of the light's view so that the shadows do not shimmer as the eye
// moves, and its depth takes in the whole world, so that whatever stands
// between the light and the square casts into it.
[[nodiscard]] std::array<ShadowCascade, kShadowCascades> shadowCascades(Vec3 eye, Vec3 forward,
                                                                        Vec3 towardsLight, Vec3 low,
                                                                        Vec3 high, int resolution,
                                                                        bool homogeneousDepth);

} // namespace mm6r::render
