#pragma once

#include "mm6r/game/party.h"

#include <cstdint>
#include <map>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace mm6r::game {

// Everything of the party a player can see, as numbers by name (08): the
// party's ("gold", "quest.12", "buff.3.expires"), each character's under
// "c<n>." ("c0.hp", "c1.stat.0", "c2.bag.17.number", "c3.worn.1.bonus").
// Only what is not 0 is kept: a name not there is 0. Names are not kept
// (they do not change), nor what lasts a moment (recovery after a blow).
using PartyState = std::map<std::string, std::int64_t>;

// The state of `party`, with the quest bits and the autonotes set.
[[nodiscard]] PartyState partyState(const Party& party, const std::set<std::int32_t>& questBits,
                                    const std::set<std::int32_t>& autonotes);

// What goes from `before` to `after`: each name whose number changed, with
// the new one (0 for one gone).
[[nodiscard]] PartyState stateChanges(const PartyState& before, const PartyState& after);

// `changes` (as stateChanges gives them) made to `state`.
void applyChanges(PartyState& state, const PartyState& changes);

// `state` at the game time `ticks`: each spell on the party or on a
// character ("buff.<n>." and "c<n>.buff.<n>.") that has ended by then is
// gone, as the game ends them (rules::expireBuffs: past its "expires").
[[nodiscard]] PartyState stateAt(PartyState state, std::int64_t ticks);

// The names whose numbers differ between `expected` and `actual`, each as
// "name: expected -> actual", in the order of the names.
[[nodiscard]] std::vector<std::string> stateMismatches(const PartyState& expected, const PartyState& actual);

} // namespace mm6r::game
