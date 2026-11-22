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
};

// Reads `clock` from the text of a rules file; the pace is required and
// positive. `source` names the file in errors.
[[nodiscard]] core::Result<Clock> parseClock(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Clock> loadClock(const std::filesystem::path& file);

} // namespace mm6r::rules
