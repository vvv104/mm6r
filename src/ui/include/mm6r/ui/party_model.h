#pragma once

#include "mm6r/ui/layout.h"

#include <cstddef>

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
//   party.<i>.recovering        "1" while character i recovers after acting (cannot be
//                               selected); never until combat (M8)
//   party.<i>.idle              "1" for a character neither selected nor recovering
//   party.<i>.present           "1" when the character exists (has a name)
//   party.food, party.gold
//   party.alarm                 none (no monsters about), seen (they see the party) or near
//                               (within a blow); none until monsters come (M8)
[[nodiscard]] Bindings partyBindings(const rules::CharacterRules& rules, const data::ItemTable& items,
                                     const game::Party& party, const rules::PartyCreationRules& creation,
                                     std::size_t selected);

} // namespace mm6r::ui
