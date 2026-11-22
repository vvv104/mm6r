#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// Where the journeys of stables and boats put the party: mechanics facts of
// the exe read in the original (08-gameplay-systems.md), the `arrivals` array
// of a rules file such as rules/mm6.json. A journey without one arrives at
// the Party Start of its map.
struct Arrival {
    std::uint32_t house = 0; // the stable or boat (2DEvents.txt)
    std::string map;         // the map it goes to, lower case (outd3.odm)
    Vec3 position{0.0f};     // the party's feet
    float yaw = 0.0f;        // radians, 0 along +x (east), counter-clockwise
};

struct Arrivals {
    std::vector<Arrival> list;

    // The arrival of the journey from `house` to `map` (any letter case);
    // null when the rules have none.
    [[nodiscard]] const Arrival* find(std::uint32_t house, std::string_view map) const;
};

// Reads `arrivals` from the text of a rules file: each with `house` (a
// positive number), `map` (a *.odm or *.blv file name), `position` (three
// numbers) and `yawDegrees`. A file without `arrivals` has none. `source`
// names the file in errors.
[[nodiscard]] core::Result<Arrivals> parseArrivals(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Arrivals> loadArrivals(const std::filesystem::path& file);

} // namespace mm6r::rules
