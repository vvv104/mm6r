#pragma once

#include "mm6r/core/result.h"

#include <cstdint>
#include <string_view>

namespace mm6r::rules {

// How a monster acts while it is not near the party (08): facts of the exe
// (ADR-0013), the `monsterActs` object of a rules file such as
// rules/mm6.json. Times are in ticks, 128 to a second.
//
// When its action is over, a dying monster is dead; any other turns to face
// the party and either stands for `stand` ticks or, `fidgetPercent` times in
// a hundred, fidgets for as long as its fidget animation lasts. A walking
// monster's animation runs on the map's time, `walkOffset` ticks further for
// each next monster; the others' from the start of their action.
struct MonsterActRules {
    std::int32_t stand = 0;
    int fidgetPercent = 0;
    std::int32_t walkOffset = 0;
};

// The `monsterActs` object of `json`; the defaults when there is none.
[[nodiscard]] core::Result<MonsterActRules> parseMonsterActs(std::string_view json, std::string_view source);

} // namespace mm6r::rules
