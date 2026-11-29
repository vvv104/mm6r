#pragma once

#include "mm6r/data/tab_table.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// MapStats.txt of icons.lod (03-data-formats.md): one row per map after
// three header rows, column 0 its number, 1 its name as the game shows it,
// 2 its file (OutE3.Odm, D01.Blv), 5 the days after which it is made anew
// ("Refil Days"), 8 its treasure level ("Tres", 0-6). Only these are read so far.
class MapStats {
public:
    struct Map {
        std::string name;
        std::string file;
        int refillDays = 0;
        int treasureLevel = 0;
    };

    // Rows whose first cell is not a number (the headers) are skipped.
    static MapStats parse(const TabTable& table);

    [[nodiscard]] const std::vector<Map>& maps() const noexcept { return m_maps; }

    // The name of the map stored in `file`, any letter case; nullopt if the
    // table has no such map.
    [[nodiscard]] std::optional<std::string_view> nameOf(std::string_view file) const;
    // The refill days of the map stored in `file`; nullopt if none.
    [[nodiscard]] std::optional<int> refillDaysOf(std::string_view file) const;
    // The treasure level of the map stored in `file`; nullopt if none.
    [[nodiscard]] std::optional<int> treasureLevelOf(std::string_view file) const;

private:
    std::vector<Map> m_maps;
};

} // namespace mm6r::data
