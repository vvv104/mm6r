#pragma once

#include "mm6r/data/item_bonus_tables.h"
#include "mm6r/rules/character.h"

#include <cstddef>
#include <functional>
#include <optional>

namespace mm6r::data {
struct Item;
class ItemTable;
} // namespace mm6r::data

namespace mm6r::rules {

// The tables a random item is made from (icons.lod).
struct ItemTables {
    const data::ItemTable* items = nullptr;
    const data::StandardBonusTable* standard = nullptr;
    const data::SpecialBonusTable* special = nullptr;
    const data::RandomItemTable* random = nullptr;
};

// A number in [0, count) for count > 0.
using Random = std::function<std::size_t(std::size_t count)>;

// The bonus group of an item for the bonus tables, by its equip stat;
// nullopt for items that take no bonus.
[[nodiscard]] std::optional<data::BonusGroup> bonusGroupOf(const data::Item& item);

// Whether a special bonus of `level` (A ... D) can come at `treasureLevel`,
// by the levels SPCITEMS.TXT gives each.
[[nodiscard]] bool specialAllowed(const data::SpecialBonusTable& table, char level,
                                  int treasureLevel) noexcept;

// A random item of treasure level 1 ... 6 (08), as the tables describe it:
// its kind by the chances of RNDITEMS.TXT at that level; a weapon may get a
// special bonus, anything else worn a standard or a special one, by the
// chances by level; a standard bonus by its chance for the group, of a
// strength in the range of the level; a special one by its chance among
// those its level allows. With `accept`, only the kinds it accepts come (a
// shop's goods). nullopt if the level has no items (of those kinds).
using ItemFilter = std::function<bool(const data::Item&)>;
[[nodiscard]] std::optional<CharacterItem> generateItem(const ItemTables& tables, int treasureLevel,
                                                        const Random& random, const ItemFilter& accept = {});

} // namespace mm6r::rules
