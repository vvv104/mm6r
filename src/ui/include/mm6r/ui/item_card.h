#pragma once

#include "mm6r/data/item_bonus_tables.h"
#include "mm6r/data/item_table.h"
#include "mm6r/data/numbered_text.h"
#include "mm6r/rules/character.h"

#include <cstdint>
#include <string>
#include <vector>

namespace mm6r::ui {

// What the card of an item looked at (a right click held, 06) says, as the
// exe writes it: its name; a broken or not identified one only that it is,
// red; else its type, its attack and damage or armor, its bonus or charges,
// its notes (ITEMS.TXT) and its value.
struct ItemCard {
    enum class State : std::uint8_t { Identified, NotIdentified, Broken };
    std::string picture; // its icon
    std::string title;
    State state = State::Identified;
    std::string status;             // red: "Broken Item", "Not Identified"
    std::vector<std::string> lines; // type, attack or armor, bonus or charges
    std::string notes;
    std::string value;
    // Who of the party may use it, its names coloured (coloured_text.h): an
    // item that asks something of its user only (rules::itemUses, the user's
    // design); shown broken or not identified too.
    std::string usedBy;
};

struct ItemCardTexts {
    const data::NumberedText* global = nullptr; // GLOBAL.TXT
    const data::StandardBonusTable* standard = nullptr;
    const data::SpecialBonusTable* special = nullptr;
};

// The card of `item` of `kind`, named `title` (its full name when identified,
// else the name until then) and worth `value` (gold: its amount).
[[nodiscard]] ItemCard itemCard(const rules::CharacterItem& item, const data::Item& kind, std::string title,
                                int value, const ItemCardTexts& texts);

} // namespace mm6r::ui
