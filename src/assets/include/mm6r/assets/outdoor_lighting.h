#pragma once

#include "mm6r/assets/indoor_lighting.h"
#include "mm6r/core/types.h"

#include <optional>
#include <span>

namespace mm6r::assets {

// The original's lighting of outdoor maps, fitted to screenshots of one view
// taken every 15 minutes through dusk and dawn and every hour by day
// (05-rendering.md): the whole map is darkened by one level (0..31, as
// indoors) that depends on the hour, with no darkening by distance; at night
// the party carries a light that brightens what is near it.

// Darkness level of outdoor maps at `hour` (0..24, wrapping). By day, 5:00 to
// 21:00, it follows the sun: 20 (1 - sin(pi (hour - 5) / 16)), 20 at sunrise
// and sunset, 0 at 13:00. At night, 21:00 to 5:00, it is 28.
[[nodiscard]] float outdoorDarkness(float hour);

// Brightness 0..1 of the sky at `hour`: full by day, dimming from 20:00 to
// 0.37 at sunset, 0.1 at night, brightening from 0.43 at 5:00 to full by 5:40.
[[nodiscard]] float outdoorSkyBrightness(float hour);

// Radius of the party's light at night, map units (assumed).
inline constexpr float kPartyLightRadius = 1000.0f;

// The light the party carries at `eye` at night, from 21:00 to 5:00; nullopt
// otherwise (at 5:00 the map is still dark, but the party's light is gone).
[[nodiscard]] std::optional<PointLight> partyLight(Vec3 eye, float hour);

// Brightness 0..1 of a point under a uniform `darkness`, lit by `lights`
// (as assets::shade, without the darkening by depth).
[[nodiscard]] float shadeUniform(float darkness, Vec3 point, std::span<const PointLight> lights);

} // namespace mm6r::assets
