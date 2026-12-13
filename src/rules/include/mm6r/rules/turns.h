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
//
// Between rounds the monsters move for `moveTicks` ticks of real time, at
// `movePace` times their pace, each step of theirs `moveStep` ticks long
// (a pursuit, a stand). A monster acting that does not attack stands
// `idle` ticks; one whose attack or flinch is over stands `rest` ticks and
// a roll below `restSpread` more. Each round over, the game's clock moves
// on by `roundClock` of its ticks.
struct TurnRules {
    int round = 0;
    int monsterRoll = 1;
    std::vector<int> monsterBelow{};
    std::vector<int> monsterStarts{};
    std::vector<int> characterStarts{};
    int leastTurn = 0;
    int lateCharacter = 0;
    int lateMonster = 0;
    int restart = 0;
    float ticksPerUnit = 0.0f;
    int moveTicks = 0;
    float movePace = 1.0f;
    int moveStep = 0;
    int idle = 0;
    int rest = 0;
    int restSpread = 1;
    float roundClock = 0.0f;
};

// The `turns` object of `json`.
[[nodiscard]] core::Result<TurnRules> parseTurnRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
