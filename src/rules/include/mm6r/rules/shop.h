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
class ItemTable;
} // namespace mm6r::data

namespace mm6r::rules {

// A row of places on a shop's shelf (measured in the original): how many
// goods it holds, the equip stats of those (an armor shop hangs armor and
// shields on its stands, puts helms and gauntlets on its board), and where:
// the middle of each place across the shelf's picture (`x`, its pixels) and
// the row the goods hang from (their tops) or stand on (their bottoms).
struct ShopRow {
    std::size_t goods = 0;
    std::vector<std::string> equip;
    bool hang = false;
    int y = 0;
    std::vector<int> x;
};

// A kind of shop, by the type of its house in 2DEvents.txt ("Weapon Shop"),
// the `shops` of a rules file (08): the picture of its shelf (icons.lod),
// how many goods it has, the equip stats of what it buys (none: anything)
// and whether it pays as a general store; the rows of its shelf, if its
// goods have places of their own (as many goods as the rows hold); whether
// it identifies and repairs what it buys and has Special goods (measured:
// weapon and armor shops do, a general store does not).
struct ShopKind {
    std::string type;
    std::string shelf;
    std::size_t goods = 0;
    std::vector<std::string> buys;
    bool general = false;
    std::vector<ShopRow> rows;
    bool identifies = false;
    bool repairs = false;
    bool special = false;
};

// A word of the designers' notes of the goods of shops ("L2 Sword,Dagger":
// the treasure level, then the kinds): the items it stands for, by their
// equip stats or their skill groups (ITEMS.TXT).
struct ShopWord {
    std::string word;
    std::vector<std::string> equip;
    std::vector<std::string> skills;
};

// A kind of guild, by the type of its house ("Element Guild"): the award a
// character must have to study there (Awards.txt) and the schools of magic
// whose spellbooks it sells.
struct GuildKind {
    std::string type;
    int award = 0;
    std::vector<std::string> schools;
};

// The guilds (`shops.guilds` of a rules file): the schools in the order of
// the spells (`spellsPerSchool` each, from 1: a spellbook's Mod1 is S<n>),
// how many books a guild has and the picture of its shelf.
struct GuildRules {
    std::vector<std::string> schools;
    int spellsPerSchool = 0;
    std::size_t goods = 0;
    std::string shelf;
    std::vector<GuildKind> kinds;

    [[nodiscard]] const GuildKind* kindOf(std::string_view type) const noexcept;
};

struct ShopRules {
    std::vector<ShopKind> kinds;
    std::vector<ShopWord> words;
    GuildRules guilds;
    // What identifying an item costs, times the multiplier of the shop
    // (`identify` of the rules: 75 measured at an armor shop of 1.5).
    int identify = 0;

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
// items of those kinds and level; with rows, each row's of those kinds
// that it holds, row after row. A place the tables have nothing for stays
// empty (an item of number 0), as one bought does (World::buy).
[[nodiscard]] std::vector<CharacterItem> shopStock(const ShopRules& rules, const ShopKind& kind,
                                                   std::string_view note, const ItemTables& tables,
                                                   const Random& random);

// The spellbooks a guild of `kind` has with the spells its row notes
// ("Type = Fire, Spells 1-7": the levels in each school from the first to
// the last number): `guilds.goods` books, each a spell of a school of
// `kind` and a level of that range at random (repeats allowed: two Wizard
// Eyes seen), shown identified; none for a note without the levels.
[[nodiscard]] std::vector<CharacterItem> guildStock(const GuildRules& rules, const GuildKind& kind,
                                                    std::string_view note, const data::ItemTable& items,
                                                    const Random& random);

// The price of identifying an item at a shop of `multiplier`, rounded down.
[[nodiscard]] int identifyPrice(const ShopRules& rules, double multiplier) noexcept;

// Whether a shop of `kind` buys `item`.
[[nodiscard]] bool shopBuys(const ShopKind& kind, const data::Item& item);

// Reads `shops` (`kinds`, `words`) from the text of a rules file. `source`
// names the file in errors.
[[nodiscard]] core::Result<ShopRules> parseShopRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
