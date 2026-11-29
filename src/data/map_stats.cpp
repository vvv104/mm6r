#include "mm6r/data/map_stats.h"

#include <algorithm>
#include <cctype>

namespace mm6r::data {

namespace {

constexpr std::size_t kNumberColumn = 0;
constexpr std::size_t kNameColumn = 1;
constexpr std::size_t kFileColumn = 2;
constexpr std::size_t kRefillColumn = 5;
constexpr std::size_t kTreasureColumn = 8;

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

} // namespace

MapStats MapStats::parse(const TabTable& table) {
    MapStats stats;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const std::string_view number = table.cell(r, kNumberColumn);
        const bool isMap = !number.empty() && std::ranges::all_of(number, [](char c) {
            return std::isdigit(static_cast<unsigned char>(c)) != 0;
        });
        if (isMap) {
            stats.m_maps.push_back({.name = std::string(table.cell(r, kNameColumn)),
                                    .file = std::string(table.cell(r, kFileColumn)),
                                    .refillDays = leadingNumber(table.cell(r, kRefillColumn)),
                                    .treasureLevel = leadingNumber(table.cell(r, kTreasureColumn))});
        }
    }
    return stats;
}

std::optional<std::string_view> MapStats::nameOf(std::string_view file) const {
    for (const Map& map : m_maps) {
        if (std::ranges::equal(map.file, file, {}, lowerAscii, lowerAscii)) {
            return map.name;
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
