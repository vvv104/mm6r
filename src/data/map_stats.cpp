#include "mm6r/data/map_stats.h"

#include <algorithm>
#include <cctype>
#include <utility>

namespace mm6r::data {

namespace {

constexpr std::size_t kNumberColumn = 0;
constexpr std::size_t kNameColumn = 1;
constexpr std::size_t kFileColumn = 2;
constexpr std::size_t kRefillColumn = 5;
constexpr std::size_t kLockColumn = 6;
constexpr std::size_t kTrapColumn = 7;
constexpr std::size_t kTreasureColumn = 8;
constexpr std::size_t kEncounterColumn = 9;
constexpr std::size_t kSharesColumn = 10;
constexpr std::size_t kMonstersColumn = 13;
constexpr std::size_t kMonsterColumns = 4;
constexpr std::size_t kTrackColumn = 25;

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

// The digits a cell begins with as a number; 0 if none.
int leadingNumber(std::string_view cell) {
    int value = 0;
    for (const char c : cell) {
        if (std::isdigit(static_cast<unsigned char>(c)) == 0) {
            break;
        }
        constexpr int kTen = 10;
        value = (value * kTen) + (c - '0');
    }
    return value;
}

// "2-4" as the exe reads it: the numbers before and after the dash.
std::pair<int, int> rangeOf(std::string_view cell) {
    while (!cell.empty() && cell.front() == ' ') {
        cell.remove_prefix(1);
    }
    const auto dash = cell.find('-');
    const int least = leadingNumber(cell.substr(0, dash));
    return {least, dash == std::string_view::npos ? least : leadingNumber(cell.substr(dash + 1))};
}

} // namespace

MapStats MapStats::parse(const TabTable& table) {
    MapStats stats;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const std::string_view number = table.cell(r, kNumberColumn);
        const bool isMap = !number.empty() && std::ranges::all_of(number, [](char c) {
            return std::isdigit(static_cast<unsigned char>(c)) != 0;
        });
        if (!isMap) {
            continue;
        }
        Map map{.name = std::string(table.cell(r, kNameColumn)),
                .file = std::string(table.cell(r, kFileColumn)),
                .refillDays = leadingNumber(table.cell(r, kRefillColumn)),
                .lock = leadingNumber(table.cell(r, kLockColumn)),
                .trapDice = leadingNumber(table.cell(r, kTrapColumn)),
                .treasureLevel = leadingNumber(table.cell(r, kTreasureColumn)),
                .encounterPercent = leadingNumber(table.cell(r, kEncounterColumn)),
                .track = leadingNumber(table.cell(r, kTrackColumn))};
        for (std::size_t i = 0; i < map.monsters.size(); ++i) {
            const std::size_t first = kMonstersColumn + (i * kMonsterColumns);
            const auto [least, most] = rangeOf(table.cell(r, first + 3));
            map.monsters.at(i) = {.percent = leadingNumber(table.cell(r, kSharesColumn + i)),
                                  .picture = std::string(table.cell(r, first)),
                                  .difficulty = leadingNumber(table.cell(r, first + 2)),
                                  .least = least,
                                  .most = most};
        }
        stats.m_maps.push_back(std::move(map));
    }
    return stats;
}

const MapStats::Map* MapStats::find(std::string_view file) const {
    const auto found = std::ranges::find_if(m_maps, [file](const Map& map) {
        return std::ranges::equal(map.file, file, {}, lowerAscii, lowerAscii);
    });
    return found == m_maps.end() ? nullptr : &*found;
}

std::optional<std::string_view> MapStats::nameOf(std::string_view file) const {
    for (const Map& map : m_maps) {
        if (std::ranges::equal(map.file, file, {}, lowerAscii, lowerAscii)) {
            return map.name;
        }
    }
    return std::nullopt;
}

std::optional<std::size_t> MapStats::numberOf(std::string_view file) const {
    for (std::size_t i = 0; i < m_maps.size(); ++i) {
        if (std::ranges::equal(m_maps[i].file, file, {}, lowerAscii, lowerAscii)) {
            return i + 1;
        }
    }
    return std::nullopt;
}

std::optional<int> MapStats::refillDaysOf(std::string_view file) const {
    for (const Map& map : m_maps) {
        if (std::ranges::equal(map.file, file, {}, lowerAscii, lowerAscii)) {
            return map.refillDays;
        }
    }
    return std::nullopt;
}

std::optional<int> MapStats::treasureLevelOf(std::string_view file) const {
    for (const Map& map : m_maps) {
        if (std::ranges::equal(map.file, file, {}, lowerAscii, lowerAscii)) {
            return map.treasureLevel;
        }
    }
    return std::nullopt;
}

} // namespace mm6r::data
