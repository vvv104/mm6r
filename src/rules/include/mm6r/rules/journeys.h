#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// A journey a stable or boat offers: a mechanics fact of the exe, which
// holds them in a table of its own and does not read the notes of
// 2DEvents.txt (08-gameplay-systems.md); the `journeys` array of a rules
// file such as rules/mm6.json.
struct Journey {
    std::uint32_t house = 0;   // the stable or boat (2DEvents.txt)
    std::string map;           // where it goes, lower case (outd3.odm)
    std::uint8_t weekdays = 0; // bit n: it leaves on weekday n, 0 Sunday .. 6 Saturday
    int days = 0;              // on the road
    Vec3 position{0.0f};       // where the party arrives: its feet
    float yaw = 0.0f;          // radians, 0 along +x (east), counter-clockwise
    std::int32_t questBit = 0; // offered only once this bit is set (Quests.txt); 0 always

    // Whether it leaves on `weekday` (0 Sunday .. 6 Saturday).
    [[nodiscard]] bool runsOn(int weekday) const noexcept;
};

struct Journeys {
    std::vector<Journey> list;

    // The journeys of `house`, in the order of the rules.
    [[nodiscard]] std::vector<const Journey*> from(std::uint32_t house) const;
};

// Reads `journeys` from the text of a rules file: each with `house` (a
// positive number), `map` (a *.odm or *.blv file name), `weekdays` (numbers
// 0..6, 0 Sunday), `days` (positive), `position` (three numbers),
// `yawDegrees` and `questBit` (0 for none). A file without `journeys` has
// none. `source` names the file in errors.
[[nodiscard]] core::Result<Journeys> parseJourneys(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Journeys> loadJourneys(const std::filesystem::path& file);

} // namespace mm6r::rules
