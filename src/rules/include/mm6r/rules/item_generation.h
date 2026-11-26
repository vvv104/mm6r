#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/item_bonus_tables.h"
#include "mm6r/rules/character.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string_view>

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

// The artifacts a random item may be (read from the exe; `artifacts` of a
// rules file such as rules/mm6.json): at treasure level `level`, `chance`
// percent of the time, one of `count` from item `first`, if not found yet and
// fewer than `most` are.
struct ArtifactRules {
    int level = 0;
    int chance = 0;
    std::int32_t first = 0;
    std::size_t count = 0;
    int most = 0;
};
[[nodiscard]] core::Result<ArtifactRules> parseArtifacts(std::string_view json, std::string_view source);
[[nodiscard]] core::Result<ArtifactRules> loadArtifacts(const std::filesystem::path& file);

// The artifacts found (one byte each, as saves keep them) under `rules`.
struct Artifacts {
    const ArtifactRules* rules = nullptr;
    std::span<std::uint8_t> found;
};

// The item is picked as the exe picks it: a roll below the sum of the
// chances, the first of the kinds taken whose running sum reaches it (a roll
// of 0 the first kind taken, whatever its chance). Without `accept`, an
// artifact may come instead (`artifacts`; it is marked found).
[[nodiscard]] std::optional<CharacterItem> generateItem(const ItemTables& tables, int treasureLevel,
                                                        const Random& random, const ItemFilter& accept = {},
                                                        const Artifacts& artifacts = {});

} // namespace mm6r::rules
