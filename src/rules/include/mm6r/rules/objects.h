#pragma once

#include "mm6r/core/result.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// How the objects of a map fly, fall and come to rest (08): facts of the
// exe (ADR-0013), the `objects` object of a rules file such as
// rules/mm6.json. Map units, seconds.
//
// An object falls at `gravity`. On the ground and at each thing it strikes
// its speed is kept at `friction` / 65536 (on the ground once a frame of the
// exe: fixed against the exe, once each 1 / `frictionFramesPerSecond` of a
// second); one on the ground slower than `restSpeed` across stops. Off a
// wall it turns back by twice the part of its speed into the wall, at least
// 1 / `leastTurn` of its speed. One that bounces goes up at half the speed
// it came down at, none below `leastBounce`. An item thrown from the hand
// leaves the eyes at `throwSpeed`, `throwPitch` (of `angleUnits` to a turn)
// above the level, towards where the pointer is. Any object, a missile too,
// that falls into water becomes the object `splash` (dobjlist.bin) standing
// `splashAbove` over the water for its lifetime (0: none).
struct ObjectRules {
    float gravity = 0.0f;
    int friction = 0;
    float frictionFramesPerSecond = 1.0f;
    float restSpeed = 0.0f;
    float leastTurn = 1.0f;
    float leastBounce = 0.0f;
    float throwSpeed = 0.0f;
    int throwPitch = 0;
    int angleUnits = 1;
    int splash = 0;
    float splashAbove = 0.0f;
    // The quest bits set when the party finds an item (picked up or found on
    // a body; read from the exe), by the item's number: `foundQuestBits`, a
    // list of [item, bit] (none if absent).
    std::map<std::int32_t, std::int32_t> foundQuestBits;
    // Steps of the maps' events not run while variable `variable` of
    // events passes the test against `value` (Compare's): gifts their
    // scripts repeat by a slip (docs, deviations W1). Only a step that is
    // the command `op`: a script fixed otherwise (GrayFace's patch, ADR-0018)
    // has another step there and runs as it is.
    struct SkippedStep {
        std::string map; // its file, in lower case
        int event = 0;
        int step = 0;
        int op = 0;
        int variable = 0;
        int value = 0;
    };
    std::vector<SkippedStep> skippedSteps;

    // What the speed keeps of itself over `seconds` on the ground.
    [[nodiscard]] float groundKeeps(float seconds) const;
    // What it keeps at a thing it strikes.
    [[nodiscard]] float strikeKeeps() const;
};

// The `objects` object of `json`; the defaults when there is none.
[[nodiscard]] core::Result<ObjectRules> parseObjectRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
