#pragma once

#include "mm6r/core/result.h"

#include <string_view>
#include <vector>

namespace mm6r::rules {

// The turn-based mode (08): facts of the exe (ADR-0013), the `turns` object
// of a rules file such as rules/mm6.json. Times are in the units of the
// queue of turns, which are a character's recovery and a monster's
// (MONSTERS.TXT Rec) taken as they are.
//
// A round is `round` units. On entering, each monster rolls random(
// `monsterRoll`): below the first of `monsterBelow` it waits the first of
// `monsterStarts`, below the second the second, else the third; the
// characters, ranked by their recovery after a blow, quickest first, wait
// `characterStarts` in turn. A character's turn costs at least `leastTurn`.
// At the start of a round a character not in the queue joins after
// `lateCharacter`, a monster after `lateMonster`, and whoever waits no more
// waits `restart`. Leaving, what one still waits becomes its recovery in
// real time, `ticksPerUnit` ticks a unit.
struct TurnRules {
    int round = 0;
    int monsterRoll = 1;
    std::vector<int> monsterBelow;
    std::vector<int> monsterStarts;
    std::vector<int> characterStarts;
    int leastTurn = 0;
    int lateCharacter = 0;
    int lateMonster = 0;
    int restart = 0;
    float ticksPerUnit = 0.0f;
};

// The `turns` object of `json`.
[[nodiscard]] core::Result<TurnRules> parseTurnRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
