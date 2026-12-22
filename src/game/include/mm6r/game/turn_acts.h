#pragma once

#include "mm6r/game/monster_acts.h"
#include "mm6r/rules/monster_acts.h"
#include "mm6r/rules/random.h"
#include "mm6r/rules/turns.h"

#include <cstdint>

namespace mm6r::game {

// What monsters do in the turn-based mode (08) outside their own phase,
// which is real time (World): while the party takes its turns, and as
// their phase closes. Read from the exe where it says so.

// What became of a monster's action as `ticks` went by (FUN_00406a80):
// over, a blow struck the party, a missile was let fly, it began to stand
// facing the party (`faces`).
struct TurnActEnd {
    bool over = false;
    bool struck = false;
    bool launched = false;
    bool faces = false;
};
// Moves a monster's action on by `ticks`; over, an attack strikes or shoots
// and a flinch ends, the monster then standing turns.rest and a roll below
// turns.restSpread facing the party; the dying are dead; anything else
// stands turns.idle facing it or fidgets (rules.fidgetPercent, `fidget` the
// length of that pose).
TurnActEnd endInTurns(MonsterAct& act, std::int32_t ticks, std::int32_t fidget, const rules::TurnRules& turns,
                      const rules::MonsterActRules& rules, const rules::Random& random);

// A monster begins to wait for the party (FUN_004063d0, FUN_00405d60):
// standing turns.moveStep facing the party (true) or, `mayFidget`,
// fidgeting (rules.fidgetPercent); the dying, dead and removed as they are
// (false).
bool standForTurns(MonsterAct& act, std::int32_t fidget, bool mayFidget, const rules::TurnRules& turns,
                   const rules::MonsterActRules& rules, const rules::Random& random);

} // namespace mm6r::game
