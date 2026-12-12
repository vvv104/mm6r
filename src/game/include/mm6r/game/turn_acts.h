#pragma once

#include "mm6r/game/monster_acts.h"
#include "mm6r/rules/monster_acts.h"
#include "mm6r/rules/random.h"
#include "mm6r/rules/turns.h"

#include <cstdint>
#include <optional>

namespace mm6r::game {

// What monsters do in the turn-based mode (08), read from the exe. Each
// returns the way the monster turns, of 2048 to a turn (nullopt: it keeps
// its way); `foe` is the party as it sees it.

// While the monsters move between rounds (FUN_00407460), a monster in the
// queue whose step is over: a hostile one at hand stands facing the party;
// one nearer than rules.attackReach goes at it, a shooting one within
// rules.closeReach circling it (`leftward` its side), each a step of
// turns.moveStep ticks; the others wander as in real time (`toStart`,
// `radius`, `speed` as wander's). One that `flees` runs from the party (flee).
std::optional<int> moveInTurns(MonsterAct& act, const Foe& foe, bool hostile, bool flees, bool shoots,
                               bool leftward, Vec2 toStart, float radius, float speed,
                               const rules::TurnRules& turns, const rules::MonsterActRules& rules,
                               const rules::Random& random);

// While the monsters move, one walking at the party (pursuing, or
// wandering) that has come within rules.meleeReach stops and stands facing
// it (FUN_00407220).
std::optional<int> stopAtParty(MonsterAct& act, const Foe& foe, const rules::TurnRules& turns,
                               const rules::MonsterActRules& rules);

// A monster's turn (FUN_00406ef0): a hostile one nearer than
// rules.attackReach makes `attack`, shooting or casting if it is `ranged`,
// else striking if at hand (`strike` the length of that pose); otherwise it
// stands turns.idle facing the party.
std::optional<int> actInTurns(MonsterAct& act, const Foe& foe, bool hostile, Attack attack, bool ranged,
                              std::int32_t strike, const rules::TurnRules& turns,
                              const rules::MonsterActRules& rules);

// What became of a monster's action in the turn-based mode as `ticks` went
// by (FUN_00406a80): over, a blow struck the party, a missile was let fly,
// it began to stand facing the party (`faces`).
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

// As a round ends (FUN_00406210... FUN_004063d0): whether a monster's
// action still has to play out first (its attack, flinch or fall), moving
// it on by `ticks`; one over and no longer: the dying dead, the flinching
// standing turns.moveStep facing the party (`faces`) or fidgeting.
struct RoundWait {
    bool waits = false;
    bool faces = false;
};
RoundWait finishForRound(MonsterAct& act, std::int32_t ticks, std::int32_t fidget,
                         const rules::TurnRules& turns, const rules::MonsterActRules& rules,
                         const rules::Random& random);

// A monster begins the movement between rounds, or after it the acting
// (FUN_004063d0, FUN_00405d60): standing turns.moveStep facing the party
// (true) or, `mayFidget`, fidgeting (rules.fidgetPercent); the dying, dead
// and removed as they are (false).
bool standForTurns(MonsterAct& act, std::int32_t fidget, bool mayFidget, const rules::TurnRules& turns,
                   const rules::MonsterActRules& rules, const rules::Random& random);

} // namespace mm6r::game
