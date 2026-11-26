#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <string_view>

namespace mm6r::rules {

// How the party moves: mechanics facts of the exe (08-gameplay-systems.md;
// read from it, ADR-0013), the `movement` object of a rules file such as
// rules/mm6.json. Map units and seconds.
struct Movement {
    float speed = 0.0f;              // walking forward, units per second
    float runFactor = 0.0f;          // forward running, × the speed; turning too
    float backFactor = 0.0f;         // back, × the speed
    float strafeFactor = 0.0f;       // to the side, × the speed
    float turnRate = 0.0f;           // radians per second (degrees in the file), walking
    float eyeHeight = 0.0f;          // above the party's feet
    float gravity = 0.0f;            // units per second squared
    float steepGravityFactor = 0.0f; // × the gravity on a steep slope
    float jumpSpeed = 0.0f;          // upward units per second at the jump
    float radius = 0.0f;             // of the party's upright cylinder
    float height = 0.0f;             // of the cylinder
    float stepHeight = 0.0f;         // the highest rise walked up without a jump
    // A triangle of terrain is steep when its corners differ by more than
    // this: the party slides along it, gravity pulling harder.
    float steepRise = 0.0f;
    float reach = 0.0f; // how far from the eye the party acts on a face (doors)
    // A fall from more than `fallHeight` above where the party lands hurts
    // each character `fallDamagePercent` % of its full HP for each 256 units.
    float fallHeight = 0.0f;
    float fallDamagePercent = 0.0f;
    // On a steep slope the exe pulls the party down at gravity × the factor
    // × the length of a frame, anew each frame: how steep a slope it climbs
    // depends on the frame rate. We take one frame length for all.
    float slideFrameSeconds = 0.0f;
    // Knobs (the exe's: false, false): whether running speeds up going back
    // and to the side too, and whether the party keeps to the ground going
    // down slopes up to 45 degrees rather than leaving it wherever it drops
    // more than a unit under its feet (the exe's hops down a slope, and its
    // throw on along a slope where a climb ends).
    bool runsAllWays = false;
    bool followsSlopesDown = false;
};

// Reads `movement` from the text of a rules file; every field is required,
// numbers positive. `source` names the file in errors.
[[nodiscard]] core::Result<Movement> parseMovement(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Movement> loadMovement(const std::filesystem::path& file);

} // namespace mm6r::rules
