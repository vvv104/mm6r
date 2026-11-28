#pragma once

#include "mm6r/data/tab_table.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mm6r::data {

// The groups of items the bonus tables give chances for, in the order of
// the columns of SPCITEMS.TXT; STDITEMS.TXT has those from Armor on.
enum class BonusGroup : std::uint8_t {
    Weapon1, // W1
    Weapon2, // W2
    Missile,
    Armor,
    Shield,
    Helm,
    Belt,
    Cloak,
    Gauntlets,
    Boots,
    Ring,
    Amulet,
};
inline constexpr std::size_t kBonusGroups = 12;
inline constexpr std::size_t kTreasureLevels = 6;

// A standard bonus of STDITEMS.TXT: a statistic and its strength.
struct StandardBonus {
    std::string statistic;                  // Might ... Poison Resistance
    std::string suffix;                     // of Might
    std::array<int, kBonusGroups> chance{}; // by group; 0 for weapons
};

// The strength of standard bonuses at a treasure level.
struct BonusRange {
    int minimum = 0;
    int maximum = 0;
};

// STDITEMS.TXT: the bonuses (rows from the one after "Bonus Stat" to the
// first empty one) and their strength by treasure level (the rows after
// "lvl").
struct StandardBonusTable {
    std::vector<StandardBonus> bonuses;               // the item's bonus number - 1
    std::array<BonusRange, kTreasureLevels> ranges{}; // by treasure level - 1

    static StandardBonusTable parse(const TabTable& table);
};

// A special bonus of SPCITEMS.TXT.
struct SpecialBonus {
    std::string description;
    std::string suffix;                     // of The Gods; Antique
    std::array<int, kBonusGroups> chance{}; // by group
    std::string value;                      // gold added, or "X 2" times
    int worth = 0;                          // the number of `value`
    char level = 'A';                       // A ... D
};

// SPCITEMS.TXT: the bonuses (rows with a level A ... D) and the treasure
// levels each level of bonus comes at (the rows "A= 3 to 4" at its end).
struct SpecialBonusTable {
    std::vector<SpecialBonus> bonuses;  // the item's special number - 1
    std::array<BonusRange, 4> levels{}; // treasure levels of A, B, C, D; 0..0 if not given

    static SpecialBonusTable parse(const TabTable& table);
};

// RNDITEMS.TXT: for each item number, its chance at each treasure level;
// then the chance of a bonus by level.
struct RandomItemTable {
    struct Entry {
        std::int32_t number = 0;
        std::array<int, kTreasureLevels> chance{};
    };
    std::vector<Entry> items;
    std::array<int, kTreasureLevels> standardChance{};      // percent, wearables
    std::array<int, kTreasureLevels> specialChance{};       // percent, wearables
    std::array<int, kTreasureLevels> weaponSpecialChance{}; // percent, weapons

    static RandomItemTable parse(const TabTable& table);
};

} // namespace mm6r::data
