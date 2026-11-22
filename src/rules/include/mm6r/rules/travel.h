#pragma once

#include "mm6r/core/result.h"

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
    // How far inside the opposite edge of the next map the party arrives.
    float arrivalInset = 0.0f;
};

// Reads `travel` from the text of a rules file; both fields are required and
// positive, the inset less than the edge. `source` names the file in errors.
[[nodiscard]] core::Result<Travel> parseTravel(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Travel> loadTravel(const std::filesystem::path& file);

} // namespace mm6r::rules
