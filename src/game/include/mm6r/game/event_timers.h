#pragma once

#include "mm6r/data/evt.h"
#include "mm6r/rules/clock.h"

#include <cstdint>
#include <optional>

namespace mm6r::game {

// Game clock ticks (GameClock) in the half-minute that the interval of a
// timer counts.
inline constexpr std::uint64_t kTicksPerHalfMinute = 128;

// When `timer` next goes off after `now` (GameClock ticks, 08-gameplay-
// systems.md): an interval after now; else at its hour, minute and second
// of the first day of the next year, month or week (weeks counted from the
// first day of the clock), or of the next day when none of them is set.
// nullopt when it never does: a time of day past the day's end, or a year or
// a month without a calendar.
[[nodiscard]] std::optional<std::uint64_t> nextFiring(const data::EvtTimer& timer, std::uint64_t now,
                                                      const rules::Clock& calendar);

} // namespace mm6r::game
