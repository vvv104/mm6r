#pragma once

#include "mm6r/data/tab_table.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// One house of 2DEvents.txt (icons.lod; 03-data-formats.md): a shop, guild,
// temple, stable, home, dungeon entrance... Map events enter a house by its
// number (SpeakInHouse).
struct House {
    std::uint32_t number = 0; // column 0
    std::string type;         // 2: "Weapon Shop", "Stables", "House R1"...
    std::string map;          // 3: the map it stands on, as noted ("E3", "D1,N isle")
    int picture = 0;          // 4: its video, numbered from 1 (rules/house_pictures.h)
    std::string name;         // 5: as the game shows it
    std::string owner;        // 6: the proprietor's name
    std::string title;        // 7: the proprietor's title
    double multiplier = 0.0;  // 12: the factor of its prices (shops, guilds, halls; 08)
    // 18 and 19: the hours it opens and closes; none for houses always open.
    std::optional<int> opens;
    std::optional<int> closes;
    // 13 to 15: for stables and boats, the routes as the designers noted them.
    std::array<std::string, 3> notes;
    // 20 and 23: a kind of picture an entrance names ("Dungeon"; the panel
    // shows the one the dialog of the move picks, rules/entrances.h) and the
    // word of the way in ("Enter").
    std::string icon;
    std::string enter;

    // Whether the house is open at `hour` (0 to below 24): always without
    // hours; from `opens` up to `closes`, past midnight when it closes earlier
    // than it opens (taverns 5-2, the thieves' guild 18-6).
    [[nodiscard]] bool openAt(float hour) const noexcept;
};

// 2DEvents.txt. Rows whose first cell is not a number (the headers) are skipped.
class HouseTable {
public:
    static HouseTable parse(const TabTable& table);

    [[nodiscard]] std::span<const House> houses() const noexcept { return m_houses; }
    // The house numbered `number`; null if there is none.
    [[nodiscard]] const House* find(std::uint32_t number) const;

private:
    std::vector<House> m_houses;
};

} // namespace mm6r::data
