#pragma once

#include "mm6r/core/result.h"

#include <cstdint>
#include <filesystem>
#include <string_view>

namespace mm6r::rules {

// Walking from one outdoor map to the next: mechanics facts of the exe
// (08-gameplay-systems.md), the `travel` object of a rules file such as
// rules/mm6.json. Map units.
struct Travel {
    // How far from the middle of its map, east-west or north-south, the party
    // can walk; past it the party goes to the neighbouring map (the terrain
    // goes on beyond it to the side of the square).
    float edge = 0.0f;
    // How far its position moves into the next map: the party arrives as far
    // inside the opposite edge as it went past this one (read from the exe).
    float wrap = 0.0f;
    // The days a walk to the next map takes, and the dialog of its panel (its
    // picture, rules/entrances.h) (read from the exe).
    int days = 0;
    std::uint8_t dialog = 0;
};

// Reads `travel` from the text of a rules file; all fields are required and
// positive, the wrap more than the edge. `source` names the file in errors.
[[nodiscard]] core::Result<Travel> parseTravel(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Travel> loadTravel(const std::filesystem::path& file);

} // namespace mm6r::rules
