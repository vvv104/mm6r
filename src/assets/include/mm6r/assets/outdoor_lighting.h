#pragma once

#include "mm6r/assets/indoor_lighting.h"
#include "mm6r/core/types.h"

#include <optional>
#include <span>

namespace mm6r::assets {

// The original's lighting of outdoor maps, fitted to screenshots of one view
// at 0:00, 5:00, 12:00, 19:00, 20:00, 21:15, 22:25 and 23:35
// (05-rendering.md): the whole map is darkened by one level (0..31, as
// indoors) that depends on the hour, with no darkening by distance; at night
// the party carries a light that brightens what is near it. The hours between
// the screenshots are interpolated (open-questions.md).

// Darkness level of outdoor maps at `hour` (0..24, wrapping): 0 by day, 7 at
// 20:00, 28 from 21:00 through the night; at 5:00 it drops to 20, at 6:00 is 7 (as 20:00) and falls
// to 0 by 7:00.
[[nodiscard]] float outdoorDarkness(float hour);

// Radius of the party's light at night, map units (assumed).
inline constexpr float kPartyLightRadius = 1000.0f;

// The light the party carries at `eye` at night, from 21:00 to 5:00; nullopt
// otherwise (at 5:00 the map is still dark, but the party's light is gone).
[[nodiscard]] std::optional<PointLight> partyLight(Vec3 eye, float hour);

// Brightness 0..1 of a point under a uniform `darkness`, lit by `lights`
// (as assets::shade, without the darkening by depth).
[[nodiscard]] float shadeUniform(float darkness, Vec3 point, std::span<const PointLight> lights);

} // namespace mm6r::assets
