#pragma once

#include "mm6r/data/tab_table.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace mm6r::data {

// A spell of Spells.txt (icons.lod; 03-data-formats.md): 99 of them, 11 a
// school in the order of the schools (fire, air, water, earth, spirit, mind,
// body, light, dark), each school under a header row.
struct Spell {
    std::uint32_t number = 0;             // column 0: 1 to 99, as a spellbook's Mod1 S<n> names it
    std::uint32_t inSchool = 0;           // 1: 1 to 11
    std::string name;                     // 2
    std::string resistance;               // 3: "Fire", "none"...
    std::string shortName;                // 4
    std::array<int, 3> cost{};            // 5 to 7: spell points at Normal, Expert, Master
    std::string description;              // 8
    std::array<std::string, 3> byMastery; // 9 to 11: what it does at Normal, Expert, Master
};

// Spells.txt. Rows whose first cell is not a number (the headers) are skipped.
class SpellTable {
public:
    static SpellTable parse(const TabTable& table);

    [[nodiscard]] std::span<const Spell> spells() const noexcept { return m_spells; }
    // The spell numbered `number`; nullptr if none is.
    [[nodiscard]] const Spell* find(std::uint32_t number) const;

private:
    std::vector<Spell> m_spells;
};

} // namespace mm6r::data
