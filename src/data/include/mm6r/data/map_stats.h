#pragma once

#include "mm6r/data/tab_table.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// MapStats.txt of icons.lod (03-data-formats.md): one row per map after
// three header rows, column 0 its number, 1 its name as the game shows it,
// 2 its file (OutE3.Odm, D01.Blv), 5 the days after which it is made anew
// ("Refil Days"), 8 its treasure level ("Tres", 0-6), 9 the chance of an
// encounter while resting, then its three monsters (read as the exe reads them),
// and 25 the track of its music ("Redbook Track").
class MapStats {
public:
    // One of the three monsters of a map: 10 to 12 their shares of the
    // encounters (%), then for each from 13 on four columns: the name of its
    // pictures without the variant letter (Goblin for GoblinA), its name
    // (not read), the difficulty (1-5) and how many come together ("2-4").
    struct Monster {
        int percent = 0;
        std::string picture; // "0" for none
        int difficulty = 0;
        int least = 0;
        int most = 0;
    };
    struct Map {
        std::string name;
        std::string file;
        int refillDays = 0;
        int lock = 0;     // a chest trap's difficulty, × 5 (the exe)
        int trapDice = 0; // a chest trap's hurt, in d20 (the exe)
        int treasureLevel = 0;
        int encounterPercent = 0;
        std::array<Monster, 3> monsters{};
        int track = 0; // 0 for none
    };

    // Rows whose first cell is not a number (the headers) are skipped.
    static MapStats parse(const TabTable& table);

    [[nodiscard]] const std::vector<Map>& maps() const noexcept { return m_maps; }

    // The name of the map stored in `file`, any letter case; nullopt if the
    // table has no such map.
    [[nodiscard]] std::optional<std::string_view> nameOf(std::string_view file) const;
    // The number of the map stored in `file` as the exe counts the maps:
    // the first row 1; nullopt if the table has no such map.
    [[nodiscard]] std::optional<std::size_t> numberOf(std::string_view file) const;
    // The refill days of the map stored in `file`; nullopt if none.
    [[nodiscard]] std::optional<int> refillDaysOf(std::string_view file) const;
    // The treasure level of the map stored in `file`; nullopt if none.
    [[nodiscard]] std::optional<int> treasureLevelOf(std::string_view file) const;
    // The row of the map stored in `file`, any letter case; nullptr if none.
    [[nodiscard]] const Map* find(std::string_view file) const;

private:
    std::vector<Map> m_maps;
};

} // namespace mm6r::data
