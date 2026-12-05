#pragma once

#include "mm6r/rules/character.h"
#include "mm6r/ui/layout.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace mm6r::data {
class ItemTable;
} // namespace mm6r::data

namespace mm6r::game {
struct Party;
} // namespace mm6r::game

namespace mm6r::rules {
struct CharacterRules;
struct PartyCreationRules;
} // namespace mm6r::rules

namespace mm6r::ui {

// The bindings of the party on the main screen (06):
//   party.<i>.face              the icon of character i's face (its set's first picture)
//   party.<i>.hp, party.<i>.sp  current over full, 0 to 1
//   party.<i>.hp.state          high (over half), half (over a quarter) or low
//   party.<i>.selected          "1" for the selected character
//   party.<i>.present           "1" when the character exists (has a name)
//   party.food, party.gold
[[nodiscard]] Bindings partyBindings(const rules::CharacterRules& rules, const data::ItemTable& items,
                                     const game::Party& party, const rules::PartyCreationRules& creation,
                                     std::size_t selected, int year, const rules::PartyBonuses& bonuses = {});

// The stone of the glass gem at a character's face, the original's readiness
// gem (the user's stones; a colour of the gem's `colors` in the layout): the
// party's alarm `alarmState` (safe, near or close: emerald, topaz, ruby),
// clear while the character recovers after an action.
[[nodiscard]] std::string alarmGem(bool recovering, std::string_view alarmState);

} // namespace mm6r::ui
