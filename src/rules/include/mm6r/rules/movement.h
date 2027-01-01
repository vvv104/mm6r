#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <string_view>

namespace mm6r::rules {

// How the party moves: mechanics facts of the exe (08-gameplay-systems.md;
// read from it, ADR-0013), the `movement` object of a rules file such as
// rules/mm6.json. Map units and seconds.
struct Movement {
    float speed = 0.0f;        // walking forward, units per second
    float runFactor = 0.0f;    // forward running, × the speed; turning too
    float backFactor = 0.0f;   // back, × the speed
    float strafeFactor = 0.0f; // to the side, × the speed
    float turnRate = 0.0f;     // radians per second (degrees in the file), walking
    float eyeHeight = 0.0f;    // above the party's feet
    float gravity = 0.0f;      // units per second squared
    float jumpSpeed = 0.0f;    // upward units per second at the jump
    float radius = 0.0f;       // of the party's upright cylinder
    float height = 0.0f;       // of the cylinder
    float stepHeight = 0.0f;   // the highest rise walked up without a jump
    // A ceiling stops the party walking under it only when lower than its
    // top by more than this (the exe's: its body is two balls, a ceiling met
    // by the upper above its centre, height - 32 + 1, rides over it).
    float ceilingGive = 0.0f;
    // Indoors the party stands this far above the floor (found in the exe at
    // 0x463c8d-0x463ce4: at or below the floor + 1 it is put there); 0 when
    // the file has none.
    float indoorLift = 0.0f;
    // A triangle of terrain is steep when its corners differ by more than
    // this: the party slides along it, gravity pulling harder.
    float steepRise = 0.0f;
    float reach = 0.0f; // how far from the eye the party acts on a face (doors)
    // A fall from more than `fallHeight` above where the party lands hurts
    // each character `fallDamagePercent` % of its full HP for each 256 units.
    float fallHeight = 0.0f;
    float fallDamagePercent = 0.0f;
    // Indoors the exe takes the top of a fall anew whenever one of its frames
    // (`indoorFallFrames` a second) begins with the party less than
    // `indoorFallAnew` over the floor (deviations.md W7): 0 when the file has
    // none, a fall indoors then as outdoors.
    float indoorFallFrames = 0.0f;
    float indoorFallAnew = 0.0f;
    // On a steep slope the party is pulled down so that it walks up no slope
    // steeper than this (radians; degrees in the file): the exe's pull went by
    // the length of its frame, so by the machine.
    float steepestClimb = 0.0f;
    // Knobs (the exe's: false, false): whether running speeds up going back
    // and to the side too, and whether the party keeps to the ground going
    // down slopes up to 45 degrees rather than leaving it wherever it drops
    // more than a unit under its feet (the exe's hops down a slope, and its
    // throw on along a slope where a climb ends).
    // The view tilted by the keys (the exe's look up and down): a step a
    // press, at most so far up or down; radians (units of `angleUnits` to a
    // turn in the file: lookStep, lookMost); 0 when the file has none.
    float lookStep = 0.0f;
    float lookMost = 0.0f;
    // The view tilted by the mouse in free look, at most so far up or down
    // (radians; degrees in the file: freeLookMostDegrees): sprites seen from
    // high above go flat (the user's limit); 0 when the file has none.
    float freeLookMost = 0.0f;
    // Flight: the highest the party flies to (the exe's), and running in
    // flight, × the walking speed (the exe's 4, forward and back), the same
    // every way, up and down too (the user's rule); 0 when the file has
    // none: no flight.
    float flyCeiling = 0.0f;
    float flyRunFactor = 0.0f;
    // In flight, not going up or down, the party sways by `flySwayHeight`
    // up and down, once every `flySwayMilliseconds` of real time (read from
    // the exe: a cosine of the clock); 0 when the file has none.
    float flySwayHeight = 0.0f;
    float flySwayMilliseconds = 0.0f;
    bool runsAllWays = false;
    bool followsSlopesDown = false;
};

// Reads `movement` from the text of a rules file; every field is required,
// numbers positive. `source` names the file in errors.
[[nodiscard]] core::Result<Movement> parseMovement(std::string_view json, std::string_view source);

[[nodiscard]] core::Result<Movement> loadMovement(const std::filesystem::path& file);

// How far above its height the swaying party is at `milliseconds` of real
// time (Movement::flySwayHeight).
[[nodiscard]] float flySway(const Movement& movement, double milliseconds) noexcept;

// How high a fall must be indoors to hurt: one whose last frame of the exe
// begins `indoorFallAnew` or more over the floor, falling from rest that
// fast, (anew * frames)^2 / (2 * gravity) (about 3500, so none in the
// original's dungeons but the deepest); `fallHeight` if that is lower or the
// file has none.
[[nodiscard]] float fallHeightIndoors(const Movement& movement) noexcept;

} // namespace mm6r::rules
