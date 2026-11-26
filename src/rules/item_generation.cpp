#include "mm6r/rules/item_generation.h"

#include "mm6r/data/item_table.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kPercent = 100;

using data::BonusGroup;

bool equalsIgnoringCase(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) {
            return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        };
        return lower(x) == lower(y);
    });
}

// An index into `weights` chosen with chances proportional to them;
// nullopt if they are all 0.
std::optional<std::size_t> pick(const std::vector<int>& weights, const Random& random) {
    int total = 0;
    for (const auto w : weights) {
        total += std::max(0, w);
    }
    if (total == 0) {
        return std::nullopt;
    }
    auto roll = static_cast<int>(random(static_cast<std::size_t>(total)));
    for (std::size_t i = 0; i < weights.size(); ++i) {
        roll -= std::max(0, weights[i]);
        if (roll < 0) {
            return i;
        }
    }
    return std::nullopt;
}

// As the exe picks a kind or a standard bonus: a roll below the sum, the
// first whose running sum reaches it (a roll of 0 the first, whatever its
// weight); nullopt if they are all 0.
std::optional<std::size_t> pickReaching(const std::vector<int>& weights, const Random& random) {
    int total = 0;
    for (const auto w : weights) {
        total += std::max(0, w);
    }
    if (total == 0) {
        return std::nullopt;
    }
    const auto roll = static_cast<int>(random(static_cast<std::size_t>(total)));
    int sum = 0;
    for (std::size_t i = 0; i < weights.size(); ++i) {
        sum += std::max(0, weights[i]);
        if (sum >= roll) {
            return i;
        }
    }
    return std::nullopt;
}

bool isWeapon(BonusGroup group) {
    return group == BonusGroup::Weapon1 || group == BonusGroup::Weapon2 || group == BonusGroup::Missile;
}

// A percent chance.
bool chance(int percent, const Random& random) {
    return std::cmp_less(random(kPercent), percent);
}

std::optional<int> pickSpecial(const data::SpecialBonusTable& table, BonusGroup group, int level,
                               const Random& random) {
    std::vector<int> weights;
    weights.reserve(table.bonuses.size());
    for (const auto& bonus : table.bonuses) {
        weights.push_back(
            specialAllowed(table, bonus.level, level) ? bonus.chance[static_cast<std::size_t>(group)] : 0);
    }
    const auto chosen = pick(weights, random);
    return chosen ? std::optional<int>(static_cast<int>(*chosen) + 1) : std::nullopt;
}

} // namespace

std::optional<BonusGroup> bonusGroupOf(const data::Item& item) {
    constexpr std::array<std::pair<std::string_view, BonusGroup>, 13> kGroups = {{
        {"Weapon", BonusGroup::Weapon1},
        {"Weapon1or2", BonusGroup::Weapon1},
        {"Weapon2", BonusGroup::Weapon2},
        {"Missile", BonusGroup::Missile},
        {"Armor", BonusGroup::Armor},
        {"Shield", BonusGroup::Shield},
        {"Helm", BonusGroup::Helm},
        {"Belt", BonusGroup::Belt},
        {"Cloak", BonusGroup::Cloak},
        {"Gauntlets", BonusGroup::Gauntlets},
        {"Boots", BonusGroup::Boots},
        {"Ring", BonusGroup::Ring},
        {"Amulet", BonusGroup::Amulet},
    }};
    for (const auto& [stat, group] : kGroups) {
        if (equalsIgnoringCase(item.equipStat, stat)) {
            return group;
        }
    }
    return std::nullopt;
}

Result<ArtifactRules> parseArtifacts(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    ArtifactRules out;
    const auto entry = root.find("artifacts");
    if (entry == root.end()) {
        return out;
    }
    if (!entry->is_object()) {
        return makeError("an object is required", std::format("{}: artifacts", source));
    }
    for (const auto* key : {"level", "chance", "first", "count", "most"}) {
        const auto value = entry->find(key);
        if (value == entry->end() || !value->is_number_unsigned()) {
            return makeError("a whole number from 0 is required",
                             std::format("{}: artifacts.{}", source, key));
        }
    }
    out.level = entry->at("level").get<int>();
    out.chance = entry->at("chance").get<int>();
    out.first = entry->at("first").get<std::int32_t>();
    out.count = entry->at("count").get<std::size_t>();
    out.most = entry->at("most").get<int>();
    return out;
}

Result<ArtifactRules> loadArtifacts(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseArtifacts(text.value(), file.generic_string());
}

bool specialAllowed(const data::SpecialBonusTable& table, char level, int treasureLevel) noexcept {
    if (level < 'A' || level > 'D') {
        return false;
    }
    const auto& range = table.levels[static_cast<std::size_t>(level - 'A')];
    return treasureLevel >= range.minimum && treasureLevel <= range.maximum;
}

std::optional<CharacterItem> generateItem(const ItemTables& tables, int treasureLevel, const Random& random,
                                          const ItemFilter& accept, const Artifacts& artifacts) {
    if (treasureLevel < 1 || std::cmp_greater(treasureLevel, data::kTreasureLevels) ||
        tables.items == nullptr || tables.random == nullptr) {
        return std::nullopt;
    }
    if (!accept && artifacts.rules != nullptr && treasureLevel == artifacts.rules->level &&
        artifacts.found.size() >= artifacts.rules->count && artifacts.rules->count > 0) {
        const auto slot = random(artifacts.rules->count);
        const bool lucky = std::cmp_less(random(kPercent), artifacts.rules->chance);
        const auto found = std::ranges::count_if(artifacts.found.first(artifacts.rules->count),
                                                 [](std::uint8_t f) { return f != 0; });
        if (lucky && artifacts.found[slot] == 0 && found < artifacts.rules->most) {
            artifacts.found[slot] = 1;
            return CharacterItem{.number = artifacts.rules->first + static_cast<std::int32_t>(slot)};
        }
    }
    const auto level = static_cast<std::size_t>(treasureLevel) - 1;
    std::vector<std::size_t> taken;
    int total = 0;
    for (std::size_t i = 0; i < tables.random->items.size(); ++i) {
        const auto& entry = tables.random->items[i];
        const auto* kind = accept ? tables.items->find(entry.number) : nullptr;
        if (!accept || (kind != nullptr && accept(*kind))) {
            taken.push_back(i);
            total += std::max(0, entry.chance[level]);
        }
    }
    if (taken.empty() || total == 0) {
        return std::nullopt;
    }
    const auto roll = static_cast<int>(random(static_cast<std::size_t>(total)));
    std::optional<std::size_t> chosen;
    int sum = 0;
    for (const auto i : taken) {
        sum += std::max(0, tables.random->items[i].chance[level]);
        if (sum >= roll) {
            chosen = i;
            break;
        }
    }
    if (!chosen) {
        return std::nullopt;
    }
    CharacterItem item{.number = tables.random->items[*chosen].number};
    const auto* kind = tables.items->find(item.number);
    const auto group = kind != nullptr ? bonusGroupOf(*kind) : std::nullopt;
    if (!group) {
        return item;
    }
    if (isWeapon(*group)) {
        if (tables.special != nullptr && chance(tables.random->weaponSpecialChance[level], random)) {
            item.special = pickSpecial(*tables.special, *group, treasureLevel, random).value_or(0);
        }
        return item;
    }
    // One roll of a hundred for both (read from the exe): below the chance of
    // a standard bonus, one; below that and the chance of a special, the other.
    const auto bonusRoll = static_cast<int>(random(kPercent));
    const int standardChance = tables.random->standardChance[level];
    if (tables.standard != nullptr && bonusRoll < standardChance) {
        std::vector<int> standard;
        standard.reserve(tables.standard->bonuses.size());
        for (const auto& bonus : tables.standard->bonuses) {
            standard.push_back(bonus.chance[static_cast<std::size_t>(*group)]);
        }
        if (const auto bonus = pickReaching(standard, random)) {
            const auto& range = tables.standard->ranges[level];
            item.bonus = static_cast<int>(*bonus) + 1;
            item.bonusStrength = range.minimum + static_cast<int>(random(static_cast<std::size_t>(
                                                     std::max(1, range.maximum - range.minimum + 1))));
        }
    } else if (tables.special != nullptr && bonusRoll >= standardChance &&
               bonusRoll < standardChance + tables.random->specialChance[level]) {
        item.special = pickSpecial(*tables.special, *group, treasureLevel, random).value_or(0);
    }
    return item;
}

} // namespace mm6r::rules
