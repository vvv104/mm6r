#include "mm6r/data/item_bonus_tables.h"

#include <string_view>
#include <utility>

namespace mm6r::data {

namespace {

std::string_view trimmed(std::string_view text) {
    const auto first = text.find_first_not_of(" \"");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = text.find_last_not_of(" \"");
    return text.substr(first, last - first + 1);
}

int numberAt(const TabTable& table, std::size_t row, std::size_t column) {
    return cellNumber(table.cell(row, column)).value_or(0);
}

// The row whose cell `column` reads `text` (spaces aside), or rowCount().
std::size_t findRow(const TabTable& table, std::size_t column, std::string_view text, std::size_t from = 0) {
    for (std::size_t r = from; r < table.rowCount(); ++r) {
        if (trimmed(table.cell(r, column)) == text) {
            return r;
        }
    }
    return table.rowCount();
}

// The number of a special bonus's value: "500", or "X 2" (times).
int worthOf(std::string_view value) {
    if (value.starts_with('X')) {
        value = trimmed(value.substr(1));
    }
    return cellNumber(value).value_or(0);
}

template <std::size_t N>
std::array<int, N> numbersFrom(const TabTable& table, std::size_t row, std::size_t firstColumn) {
    std::array<int, N> out{};
    for (std::size_t i = 0; i < N; ++i) {
        out[i] = numberAt(table, row, firstColumn + i);
    }
    return out;
}

} // namespace

StandardBonusTable StandardBonusTable::parse(const TabTable& table) {
    constexpr auto kFirstGroup = static_cast<std::size_t>(BonusGroup::Armor);
    constexpr std::size_t kWearableGroups = kBonusGroups - kFirstGroup;
    StandardBonusTable out;
    const auto header = findRow(table, 0, "Bonus Stat");
    for (std::size_t r = header + 1; r < table.rowCount(); ++r) {
        const auto statistic = trimmed(table.cell(r, 0));
        if (statistic.empty()) {
            if (!out.bonuses.empty()) {
                break;
            }
            continue;
        }
        StandardBonus bonus{.statistic = std::string(statistic),
                            .suffix = std::string(trimmed(table.cell(r, 1))),
                            .chance = {}};
        const auto chances = numbersFrom<kWearableGroups>(table, r, 2);
        for (std::size_t g = 0; g < kWearableGroups; ++g) {
            bonus.chance[kFirstGroup + g] = chances[g];
        }
        out.bonuses.push_back(std::move(bonus));
    }
    const auto levels = findRow(table, 1, "lvl");
    for (std::size_t r = levels + 1; r < table.rowCount(); ++r) {
        const auto level = cellNumber(table.cell(r, 1));
        if (!level || *level < 1 || std::cmp_greater(*level, kTreasureLevels)) {
            continue;
        }
        out.ranges[static_cast<std::size_t>(*level) - 1] = {.minimum = numberAt(table, r, 2),
                                                            .maximum = numberAt(table, r, 3)};
    }
    return out;
}

SpecialBonusTable SpecialBonusTable::parse(const TabTable& table) {
    constexpr std::size_t kValueColumn = 2 + kBonusGroups;
    constexpr std::size_t kLevelColumn = kValueColumn + 1;
    SpecialBonusTable out;
    const auto header = findRow(table, 0, "Bonus Stat");
    for (std::size_t r = header + 1; r < table.rowCount(); ++r) {
        // "A= 3 to 4": the treasure levels of the bonuses of level A.
        const auto first = trimmed(table.cell(r, 0));
        if (first.size() > 2 && first[0] >= 'A' && first[0] <= 'D' && first[1] == '=') {
            const auto to = first.find(" to ");
            if (to != std::string_view::npos) {
                out.levels[static_cast<std::size_t>(first[0] - 'A')] = {
                    .minimum = cellNumber(first.substr(2, to - 2)).value_or(0),
                    .maximum = cellNumber(first.substr(to + 4)).value_or(0)};
            }
            continue;
        }
        const auto level = trimmed(table.cell(r, kLevelColumn));
        if (level.size() != 1 || level[0] < 'A' || level[0] > 'D') {
            continue;
        }
        out.bonuses.push_back({.description = std::string(trimmed(table.cell(r, 0))),
                               .suffix = std::string(trimmed(table.cell(r, 1))),
                               .chance = numbersFrom<kBonusGroups>(table, r, 2),
                               .value = std::string(trimmed(table.cell(r, kValueColumn))),
                               .worth = worthOf(trimmed(table.cell(r, kValueColumn))),
                               .level = level[0]});
    }
    return out;
}

RandomItemTable RandomItemTable::parse(const TabTable& table) {
    RandomItemTable out;
    const auto header = findRow(table, 0, "Item #");
    std::size_t r = header + 1;
    for (; r < table.rowCount(); ++r) {
        const auto number = cellNumber(table.cell(r, 0));
        if (!number) {
            if (!out.items.empty()) {
                break;
            }
            continue;
        }
        if (*number > 0) {
            out.items.push_back({.number = *number, .chance = numbersFrom<kTreasureLevels>(table, r, 2)});
        }
    }
    const auto standard = findRow(table, 1, "Standard", r);
    if (standard < table.rowCount()) {
        out.standardChance = numbersFrom<kTreasureLevels>(table, standard, 2);
    }
    const auto special = findRow(table, 1, "Special", r);
    if (special < table.rowCount()) {
        out.specialChance = numbersFrom<kTreasureLevels>(table, special, 2);
    }
    const auto weapons = findRow(table, 0, "Weapons", r);
    if (weapons < table.rowCount()) {
        out.weaponSpecialChance = numbersFrom<kTreasureLevels>(table, weapons, 2);
    }
    return out;
}

} // namespace mm6r::data
