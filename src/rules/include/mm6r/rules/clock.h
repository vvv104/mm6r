#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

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
    // The moon's phases by the day of the month (measured: the original's
    // Time in Enroth): each from its day on (the first from day 1), its
    // name (GLOBAL.TXT) and its picture (icons.lod).
    struct MoonPhase {
        int from = 1;
        int text = 0;
        std::string picture;
    };
    std::vector<MoonPhase> moon{};
    // The parts of the day by the hour (measured: Time in Enroth): each from
    // its hour on (the first from 0), its name (GLOBAL.TXT).
    struct DayPart {
        int from = 0;
        int text = 0;
    };
    std::vector<DayPart> dayParts{};
};

// The part of the day at `hour` (0..23); null without parts.
[[nodiscard]] const Clock::DayPart* dayPartAt(const Clock& clock, int hour) noexcept;

// The moon's phase on `day` of a month (1-based); null without phases.
[[nodiscard]] const Clock::MoonPhase* moonOn(const Clock& clock, int day) noexcept;

// Reads `clock` from the text of a rules file; every field is required, the
// pace, the days and the months positive, the weekday 0..6; `moon`, if
// there, the phases from day 1 on, each a later day than the one before;
// `dayParts`, if there, the parts from hour 0 on, each later, below 24.
// `source` names the file in errors.
[[nodiscard]] core::Result<Clock> parseClock(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Clock> loadClock(const std::filesystem::path& file);

} // namespace mm6r::rules
