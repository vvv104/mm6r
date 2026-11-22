#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <string_view>

namespace mm6r::rules {

// The pace of the game's clock: a mechanics fact of the exe, measured in the
// original (08-gameplay-systems.md), the `clock` object of a rules file such
// as rules/mm6.json.
struct Clock {
    // Game seconds that pass in one real second; 0 stops the clock.
    float gameSecondsPerRealSecond = 0.0f;
    // The calendar: days in a month, months in a year, the year the clock
    // starts in and the weekday of its first day (0 Sunday .. 6 Saturday).
    int daysPerMonth = 0;
    int monthsPerYear = 0;
    int firstYear = 0;
    int firstWeekday = 0;
};

// Reads `clock` from the text of a rules file; every field is required, the
// pace, the days and the months positive, the weekday 0..6. `source` names
// the file in errors.
[[nodiscard]] core::Result<Clock> parseClock(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Clock> loadClock(const std::filesystem::path& file);

} // namespace mm6r::rules
