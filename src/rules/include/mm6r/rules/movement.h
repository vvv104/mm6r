#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <string_view>

namespace mm6r::rules {

// How the party moves: mechanics facts of the exe (08-gameplay-systems.md),
// the `movement` object of a rules file such as rules/mm6.json. Map units
// and seconds.
struct Movement {
    float speed = 0.0f;      // units per second
    float turnRate = 0.0f;   // radians per second (degrees in the file)
    float eyeHeight = 0.0f;  // above the party's feet
    float gravity = 0.0f;    // units per second squared
    float jumpSpeed = 0.0f;  // upward units per second at the jump
    float radius = 0.0f;     // of the party's upright cylinder
    float height = 0.0f;     // of the cylinder
    float stepHeight = 0.0f; // the highest rise walked up without a jump
    float maxSlope = 0.0f;   // radians (degrees in the file): steeper terrain is not climbed
    float reach = 0.0f;      // how far from the eye the party acts on a face (doors)
};

// Reads `movement` from the text of a rules file; every field is required and
// positive. `source` names the file in errors.
[[nodiscard]] core::Result<Movement> parseMovement(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Movement> loadMovement(const std::filesystem::path& file);

} // namespace mm6r::rules
