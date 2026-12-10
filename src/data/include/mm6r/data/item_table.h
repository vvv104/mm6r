#pragma once

#include "mm6r/data/tab_table.h"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace mm6r::data {

// One item kind of ITEMS.TXT (icons.lod; 03-data-formats.md).
struct Item {
    std::uint32_t number = 0; // column 0
    std::string picture;      // 1: its icon in icons.lod
    std::string name;         // 2
    std::uint32_t value = 0;  // 3: gold
    std::string equipStat;    // 4: how it is used (Weapon, Weapon1or2, Missile, Armor, Shield, Ring...)
    std::string skillGroup;   // 5: the skill it uses (Sword ... Plate), or Club, Misc
    std::string mod1;         // 6: a weapon's dice (3d3), armor's armor class, S<n> a spell, P<n> a potion
    std::int32_t mod2 = 0;    // 7: a weapon's bonus to attack and damage, armor's to armor class
    std::string material;     // 8: Artifact, Relic, or what else is written
    int difficulty = 0;       // 9 (ID/Rep/St): how hard it is to identify and repair
    std::string unidentifiedName; // 10: its name until identified
    std::uint16_t sprite = 0;     // 11: its object kind on the ground (dobjlist.bin)
    std::int32_t equipX = 0;      // 13, 14: where it is drawn on the paper doll (the screen's
    std::int32_t equipY = 0;      //   640x480, its top left); 0 and 0 for what is not drawn
    std::string notes;            // 15: what it is, without the quotes about it
};

// ITEMS.TXT. Rows whose first cell is not a positive number (the headers
// and the empty item 0) are skipped.
class ItemTable {
public:
    static ItemTable parse(const TabTable& table);

    [[nodiscard]] std::span<const Item> items() const noexcept { return m_items; }
    // The item of number `number`; null if none.
    [[nodiscard]] const Item* find(std::int32_t number) const;

private:
    std::vector<Item> m_items;
};

} // namespace mm6r::data
