#pragma once

#include "mm6r/data/tab_table.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// Dice as the tables write them: "<count>D<sides>+<bonus>".
struct Dice {
    int count = 0;
    int sides = 0;
    int bonus = 0;
};

// One kind of monster of MONSTERS.TXT (icons.lod; 03-data-formats.md), read
// as the exe reads it. The words of the table (attack types, missiles, the
// bonus, the spell) are kept as written: what they stand for is the rules'.
struct MonsterKind {
    struct Attack {
        std::string type;    // Phys, Fire, Elec, Cold, Pois, Ener, Magic
        Dice damage;         // a bare number is that many dice of one side
        std::string missile; // "0" for none
    };

    int number = 0;      // column 0: the kind, as dmonlist.bin numbers it
    std::string picture; // 1: its pictures' name (ArcherA)
    std::string name;    // 2
    int level = 0;       // 3
    int hitPoints = 0;   // 4: "1,080" is 1080
    int armorClass = 0;  // 5
    int experience = 0;  // 6: "1,064" is 1064
    // 7: "<chance>%<gold dice>+L<item level><item kind>", every part
    // optional; gold dice without a chance are always given (100), "0"
    // gives nothing (chance 0).
    struct Treasure {
        int chance = 0;
        Dice gold; // count and sides only
        int itemLevel = 0;
        std::string itemKind; // ITEMS.TXT's kind word (Sword, Misc); empty for any
    } treasure;
    int quest = 0;               // 8
    bool flies = false;          // 9: Y
    std::string move;            // 10: Short, Med, Long, Free
    std::string ai;              // 11: Normal, Aggress, Wimp, Suicidal
    int hostility = 0;           // 12
    int speed = 0;               // 13
    int recovery = 0;            // 14
    std::string preference;      // 15: whom it attacks first, as written
    std::string bonus;           // 16: what its hits also do (Curse, BrkArmor); "0" for nothing
    int bonusTimes = 1;          // 16: "x2" after the bonus
    Attack attack;               // 17 to 19
    int secondAttackPercent = 0; // 20
    Attack secondAttack;         // 21 to 23
    int spellPercent = 0;        // 24
    std::string spell;           // 25: "Fire Bolt,N,4" is Fire Bolt...
    char spellMastery = 'N';     // ...cast at Normal (N, E, M)...
    int spellSkill = 0;          // ...with skill 4; no spell: empty, skill 0
    // 26 to 31: fire, electricity, cold, poison, physical, magic; nullopt
    // where it is immune ("Imm").
    std::array<std::optional<int>, 6> resistances{};
};

// MONSTERS.TXT. Rows whose first cell is not a number are skipped; as in the
// exe, the first empty cell ends a row (the cells after it are not read).
class MonsterTable {
public:
    static MonsterTable parse(const TabTable& table);

    [[nodiscard]] const std::vector<MonsterKind>& kinds() const noexcept { return m_kinds; }
    // The kind numbered `number` (column 0); nullptr if none.
    [[nodiscard]] const MonsterKind* byNumber(int number) const noexcept;

private:
    std::vector<MonsterKind> m_kinds;
};

// "AdB+C" (A, B or C may be missing; a bare number N is N dice of one side);
// nullopt for a cell that is neither.
[[nodiscard]] std::optional<Dice> parseDice(std::string_view cell);

} // namespace mm6r::data
