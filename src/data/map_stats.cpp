#include "mm6r/data/map_stats.h"

#include <algorithm>
#include <cctype>

namespace mm6r::data {

namespace {

constexpr std::size_t kNumberColumn = 0;
constexpr std::size_t kNameColumn = 1;
constexpr std::size_t kFileColumn = 2;

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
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
                                    .file = std::string(table.cell(r, kFileColumn))});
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

} // namespace mm6r::data
