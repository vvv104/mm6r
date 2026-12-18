#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <string_view>

namespace mm6r::rules {

// Where the sun and the moon stand (08-gameplay-systems.md; the `sky`
// object of a rules file; ours, the user's design). The world's x points
// east, y north, z up. The sun rises due east at `sunrise` and sets due
// west at `sunset` (the hours the exe's daylight begins and ends, found in
// the exe at 0x47b910), passing south of the zenith as seen from
// `latitude` degrees north; the night takes the other half of its circle.
// The moon goes `month` days from new to new, new at day `newAt` of the
// month (0: its first day's start), so the full moon rises as the sun sets
// and each night later; it swings `swing` degrees north and south of the
// sun's circle over `swingDays` days, so that it rises and sets at
// another place and climbs to another height from night to night.
struct SkyRules {
    double latitude = 0.0; // degrees
    double sunrise = 6.0;  // hours
    double sunset = 18.0;
    double month = 28.0; // days
    double newAt = 0.0;  // day of the month
    double swing = 0.0;  // degrees
    double swingDays = 1.0;
};

// The unit vector to the sun at `hour` (0 to below 24); below the horizon
// (z < 0) at night.
[[nodiscard]] Vec3 sunDirection(const SkyRules& rules, double hour) noexcept;

// The moon's phase at `days` since the first day's midnight: 0 new, 0.5
// full, on to 1.
[[nodiscard]] double moonPhase(const SkyRules& rules, double days) noexcept;

// The share of the moon's face lit (0 new, 1 full) at that phase.
[[nodiscard]] double moonLight(double phase) noexcept;

// The unit vector to the moon at `days` since the first day's midnight.
[[nodiscard]] Vec3 moonDirection(const SkyRules& rules, double days) noexcept;

// A direction seen at `hour` (x east, y north, z up) in the stars' own
// frame, which turns round the sky's pole with the sun: the stars rise in
// the east and set in the west with it and with the moon. z points to the
// pole; the sun stands at x 1 whatever the hour. A turn of the frame only,
// so it maps a sum of directions to the sum of theirs.
[[nodiscard]] Vec3 toStars(const SkyRules& rules, double hour, Vec3 seen) noexcept;

[[nodiscard]] core::Result<SkyRules> parseSkyRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
