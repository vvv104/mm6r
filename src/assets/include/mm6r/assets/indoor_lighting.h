#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"

#include <cstddef>
#include <span>
#include <vector>

namespace mm6r::assets {

// The original's indoor lighting, as measured against it (05-rendering.md):
// a surface is darkened by a level from 0 (as the texture) to 31 (black),
// brightness = (31 - level) / 31. The level grows in proportion to the view
// depth up to the darkness of the surface's sector, reached at
// kFullDarknessDepth map units; a light brings it down near itself, to
// 31 - brightness at the light and back to 31 at its radius. The lowest of
// these levels counts.
inline constexpr float kDarknessLevels = 31.0f;
inline constexpr float kFullDarknessDepth = 550.0f;

struct PointLight {
    Vec3 position{0.0f};
    float radius = 0.0f;
    float brightness = 0.0f; // 0..31; lights that darken (negative) are not used
    std::size_t sector = 0;
    // Of a sector's list: it lights the faces of `sector` alone (read from
    // the exe, 0x493a90); else (the party's light) any face.
    bool listed = false;
};

// The lights of an indoor map, each in the sector whose light list holds it.
std::vector<PointLight> indoorLights(const data::BlvMap& map);

// Brightness 0..1 of a point at view depth `depth` in a sector of darkness
// `darkness`, lit by `lights`.
[[nodiscard]] float shade(float darkness, float depth, Vec3 point, std::span<const PointLight> lights);

// The lights of the flagged sectors (every sector if `sectors` is empty),
// nearest to `eye` first, at most `count`.
[[nodiscard]] std::vector<PointLight> nearestLights(std::span<const PointLight> lights,
                                                    const std::vector<bool>& sectors, Vec3 eye,
                                                    std::size_t count);

} // namespace mm6r::assets
