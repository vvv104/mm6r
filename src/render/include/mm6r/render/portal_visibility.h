#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/render/camera.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace mm6r::render {

// Sector of an indoor map that holds `point`: among the sectors whose box
// holds it, the one whose floor (or fluid) polygon right under the point is
// highest; a floor up to kFloorTolerance above the point still counts.
// nullopt if the point is in no sector (05-rendering.md).
inline constexpr float kFloorTolerance = 64.0f;
[[nodiscard]] std::optional<std::size_t> findSector(const data::BlvMap& map, Vec3 point);

// Sectors seen from `camera`, which is in sector `start`, through the
// portals: flags indexed by sector. A sector is seen when a chain of portals
// leads to it and every portal of the chain is on screen within the screen
// rectangle of the portals before it. `aspect` is the viewport width / height.
[[nodiscard]] std::vector<bool> visibleSectors(const data::BlvMap& map, const Camera& camera, float aspect,
                                               std::size_t start);

} // namespace mm6r::render
