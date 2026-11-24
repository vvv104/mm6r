#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/item_generation.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {
struct Item;
} // namespace mm6r::data

namespace mm6r::rules {

// A kind of shop, by the type of its house in 2DEvents.txt ("Weapon Shop"),
// the `shops` of a rules file (08): the picture of its shelf (icons.lod),
// how many goods it has, the equip stats of what it buys (none: anything)
// and whether it pays as a general store.
struct ShopKind {
    std::string type;
    std::string shelf;
    std::size_t goods = 0;
    std::vector<std::string> buys;
    bool general = false;
};

// A word of the designers' notes of the goods of shops ("L2 Sword,Dagger":
// the treasure level, then the kinds): the items it stands for, by their
// equip stats or their skill groups (ITEMS.TXT).
struct ShopWord {
    std::string word;
    std::vector<std::string> equip;
    std::vector<std::string> skills;
};

struct ShopRules {
    std::vector<ShopKind> kinds;
    std::vector<ShopWord> words;

    // The kind of a house of `type`; null if it is no shop.
    [[nodiscard]] const ShopKind* kindOf(std::string_view type) const noexcept;
};

// The goods a note describes: the treasure level and the kinds of items
// (any of its words, in any letter case; words not known are passed over).
// nullopt for a note that does not begin with the level ("L1 ...").
struct ShopGoods {
    int level = 0;
    std::vector<const ShopWord*> words;

    [[nodiscard]] bool accepts(const data::Item& item) const;
};
[[nodiscard]] std::optional<ShopGoods> goodsOf(const ShopRules& rules, std::string_view note);

// What a shop of `kind` has with the goods of `note`: `kind.goods` random
// items of those kinds and level (fewer if the tables have none).
[[nodiscard]] std::vector<CharacterItem> shopStock(const ShopRules& rules, const ShopKind& kind,
                                                   std::string_view note, const ItemTables& tables,
                                                   const Random& random);

// Whether a shop of `kind` buys `item`.
[[nodiscard]] bool shopBuys(const ShopKind& kind, const data::Item& item);

// Reads `shops` (`kinds`, `words`) from the text of a rules file. `source`
// names the file in errors.
[[nodiscard]] core::Result<ShopRules> parseShopRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
