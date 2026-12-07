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
// Torch Light makes it reach `reach` times as far (its power; read from the
// exe).
[[nodiscard]] std::optional<PointLight> partyLight(Vec3 eye, float hour, float reach = 1.0f);

// Brightness 0..1 of a point under a uniform `darkness`, lit by `lights`
// (as assets::shade, without the darkening by depth).
[[nodiscard]] float shadeUniform(float darkness, Vec3 point, std::span<const PointLight> lights);

// The light fog over what is drawn of the neighbouring maps (ours, the
// user's choice; 05-rendering.md): none within the square the party walks
// (`edge` from the middle), thickening smoothly beyond it, full `depth`
// beyond, where the band of a neighbour ends; the sea beyond is the fog, and
// the sky fades into it at the horizon. The world and sky shaders hold the
// same formula. Share 0..1 at `position` (the map's x, y).
[[nodiscard]] float fogShare(Vec2 position, float edge, float depth);

// The colour of the fog by day: a dull light grey a little blue, as a mist
// dims the light; it darkens by the hour as the sky does.
inline constexpr Vec3 kFogColour{0.70f, 0.72f, 0.76f};

// The sky's band of fog at the horizon: the sine of its height, about 3.4
// degrees, fading in smoothly from its top.
inline constexpr float kFogSky = 0.06f;

} // namespace mm6r::assets
