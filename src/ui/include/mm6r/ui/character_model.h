#pragma once

#include "mm6r/ui/layout.h"
#include "mm6r/ui/paper_doll.h"
#include "mm6r/ui/strings.h"

#include <array>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {
class ItemTable;
class NumberedText;
} // namespace mm6r::data

namespace mm6r::rules {
struct Character;
struct CharacterRules;
} // namespace mm6r::rules

namespace mm6r::ui {

// The colour of an award's line by its number (read from the exe;
// ui/awards.json): the first whose `below` is above the number, the last
// (no `below`) for the rest.
struct AwardColour {
    std::optional<std::size_t> below;
    std::string colour; // "#RRGGBB"
};
[[nodiscard]] core::Result<std::vector<AwardColour>> parseAwardColours(std::string_view json,
                                                                       std::string_view source);

// The texts a character window reads from the player's data.
struct CharacterTexts {
    const data::NumberedText* global = nullptr; // GLOBAL.TXT
    std::vector<std::string> classNames;        // Class.txt, by its row from 0 (Knight)
    const Strings* strings = nullptr;           // our own (N/A)
    const data::NumberedText* awards = nullptr; // Awards.txt
    const PaperDoll* doll = nullptr;            // how the doll is drawn
    bool ringView = false;                      // the doll shows the rings
    std::span<const AwardColour> awardColours;  // the colours of the awards' lines
    std::map<std::size_t, int> awardCounts{};   // the numbers in their texts, by their bits
    std::string pointedSkill{};                 // "weapons.0": the one under the pointer
};

// The bindings of the character window (06, 08) for `character` in `year`:
//   global.<n>                  the text n of GLOBAL.TXT
//   name, class, title          "Roderick", "Paladin", "Roderick the Paladin" (GLOBAL.TXT 429)
//   skillPoints, experience
//   stat.<might|...|luck>.now/.base/.state, hp, sp, ac, level, age, resist.<0-4>
//                               as now and as at base (hp and sp: current and full);
//                               .state is same, higher, lower or low (below lowPercent
//                               of the base)
//   condition, condition.state  the main condition's name (GLOBAL.TXT), good or bad
//   quickSpell                  None (GLOBAL.TXT 153) until spells
//   attack, damage, shoot, shootDamage  "+2", "5 - 11" (or "5"), N/A without a bow
//   inventory.count, inventory.<n>.icon, .cell   the items of the bag and their top left cells
//   inventory.<n>.state         broken, unidentified or empty
//   doll.count, doll.<n>.icon, .at  the pictures of the paper doll back to front;
//                               .state of a worn item's: broken, unidentified or none
//                               (ui::dollLayers) and where ("x,y")
//   awards.count, awards.<n>    the awards the character has (Awards.txt), by their bit
[[nodiscard]] Bindings characterBindings(const rules::CharacterRules& rules, const data::ItemTable& items,
                                         const rules::Character& character, int year,
                                         const CharacterTexts& texts, int lowPercent,
                                         const rules::PartyBonuses& party = {});

} // namespace mm6r::ui
