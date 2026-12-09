#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/item_generation.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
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
// how many goods it has, what it buys by the equip stats or the skill
// groups of ITEMS.TXT (none of either: anything), the item numbers no shop
// takes (`shops.refused`: from, to, or from on with no `to`; read from the
// exe) and whether it pays as a general store; the rows of its shelf, if its
// goods have places of their own (as many goods as the rows hold); whether
// it identifies and repairs what it buys and has Special goods (read from
// the exe: weapon, armor and magic shops do, a general store does not).
struct ShopKind {
    std::string type;
    std::string shelf;
    std::size_t goods = 0;
    std::vector<std::string> buys;
    std::vector<std::string> buysSkills;
    std::vector<std::pair<std::int32_t, std::int32_t>> refused;
    bool general = false;
    std::vector<ShopRow> rows;
    bool identifies = false;
    bool repairs = false;
    bool special = false;
};

// A kind of item the exe's tables of goods name by its number (read from
// the exe, ADR-0013): the items it stands for, by their equip stats or their
// skill groups (ITEMS.TXT, in any letter case).
struct ItemKind {
    std::vector<std::string> equip;
    std::vector<std::string> skills;

    [[nodiscard]] bool accepts(const data::Item& item) const;
};

// What a shop of a house has, its usual or its Special goods (read from the
// exe): the treasure level and, for each part of its places (an armor
// shop's rows, in their order), the four kinds a place is one of, equally;
// or, for a general store, what a place is, equally of the six: an item by
// its number, or 0 for a random one of `ShopRules::randomKinds`.
struct HouseGoods {
    int level = 0;
    std::vector<std::vector<int>> kinds;
    std::vector<std::int32_t> picks;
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
// how many books a guild has and the picture of its shelf; how many of the
// first spells of a school each guild sells, by house (read from the exe).
struct GuildRules {
    std::vector<std::string> schools;
    int spellsPerSchool = 0;
    std::map<std::uint32_t, int> spellsSold;
    std::size_t goods = 0;
    std::string shelf;
    std::vector<GuildKind> kinds;

    [[nodiscard]] const GuildKind* kindOf(std::string_view type) const noexcept;
};

struct ShopRules {
    std::vector<ShopKind> kinds;
    std::map<int, ItemKind> itemKinds; // by the exe's number
    std::vector<int> randomKinds;      // a general store's random place, by a roll of their count
    std::map<std::uint32_t, std::array<HouseGoods, 2>> goods; // by house: usual, Special
    GuildRules guilds;

    // The kind of a house of `type`; null if it is no shop.
    [[nodiscard]] const ShopKind* kindOf(std::string_view type) const noexcept;
    // The goods of the house `number`, its usual or Special ones; null if none.
    [[nodiscard]] const HouseGoods* goodsOf(std::uint32_t number, bool special) const noexcept;
};

// What a shop of `kind` has with `goods` (read from the exe): `kind.goods`
// places, each of a kind of its part picked equally (or a pick of a general
// store) and a random item of that kind and level; shown identified. A
// place the tables have nothing for stays empty (an item of number 0), as
// one bought does (World::buy).
[[nodiscard]] std::vector<CharacterItem> shopStock(const ShopRules& rules, const ShopKind& kind,
                                                   const HouseGoods& goods, const ItemTables& tables,
                                                   const Random& random);

// The spellbooks the guild `house` of `kind` has (read from the exe; its
// row in 2DEvents.txt notes the same, "Type = Fire, Spells 1-7"):
// `guilds.goods` books, each a spell of a school of `kind` and of the first
// `spellsSold` of the house at random (repeats allowed: two Wizard Eyes
// seen), shown identified; none for a house not listed.
[[nodiscard]] std::vector<CharacterItem> guildStock(const GuildRules& rules, const GuildKind& kind,
                                                    std::uint32_t house, const data::ItemTable& items,
                                                    const Random& random);

// Whether a shop of `kind` buys `item`.
[[nodiscard]] bool shopBuys(const ShopKind& kind, const data::Item& item);

// What a shop's Sell All, Identify All and Repair All take (the user's
// design): an item of the bag the shop deals in (`known` is its kind); Sell
// All one known, whole and not an artifact of `artifacts`, Identify All one
// not known, Repair All one broken.
enum class ShopAll : std::uint8_t { Sell, Identify, Repair };
[[nodiscard]] bool takenByAll(ShopAll all, const ShopKind& kind, const data::Item& known,
                              const CharacterItem& item, const ArtifactRules& artifacts);

// Whether `all` of items of `total` gold is done for a party with `gold`
// (the user's design, all or nothing): Sell All always, Identify All and
// Repair All only when the party pays for all of it.
[[nodiscard]] bool paysForAll(ShopAll all, std::int64_t total, std::int64_t gold) noexcept;

// Reads `shops` (`kinds`, `itemKinds`, `randomKinds`, `goods`, `guilds`)
// from the text of a rules file. `source` names the file in errors.
[[nodiscard]] core::Result<ShopRules> parseShopRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
