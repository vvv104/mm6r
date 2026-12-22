#pragma once

#include "mm6r/core/result.h"

#include <string_view>
#include <vector>

namespace mm6r::rules {

// The turn-based mode (08): facts of the exe (ADR-0013), the `turns` object
// of a rules file such as rules/mm6.json. Times are in the units of the
// party's queue of turns, which are a character's recovery taken as it is,
// `ticksPerUnit` ticks of real time a unit.
//
// A round is `round` units: the party's phase, then the monsters' (the
// user's design, deviations W22), who live `round` units of real time in
// theirs. On entering, the characters, ranked by their recovery after a
// blow, quickest first, wait `characterStarts` in turn. A character's turn
// costs at least `leastTurn`. At the start of a round a character not in
// the queue joins after `lateCharacter`. Leaving, what one still waits
// becomes its recovery in real time.
//
// Out of their phase the monsters stand facing the party `moveStep` ticks
// at a time, or fidget; one whose attack or flinch is over stands `rest`
// ticks and a roll below `restSpread` more, and anything else `idle`.
// Each round over, the game's clock moves on by `roundClock` of its ticks.
// The monsters' phase, and the missiles flying in it, play `monsterPace`
// times as fast as real time: as far and as many blows, sooner (the user's
// design, as the original's quick moves in turns are seen).
struct TurnRules {
    int round = 0;
    std::vector<int> characterStarts{};
    int leastTurn = 0;
    int lateCharacter = 0;
    float ticksPerUnit = 0.0f;
    int moveStep = 0;
    int idle = 0;
    int rest = 0;
    int restSpread = 1;
    float roundClock = 0.0f;
    float monsterPace = 1.0f;
};

// The `turns` object of `json`.
[[nodiscard]] core::Result<TurnRules> parseTurnRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
