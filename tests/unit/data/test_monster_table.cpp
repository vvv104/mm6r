#include "mm6r/data/monster_table.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>

using mm6r::data::MonsterTable;
using mm6r::data::parseDice;
using mm6r::data::TabTable;

namespace {

// Two header rows and a row per kind; the cells of a kind are made up.
MonsterTable tableOf(const std::string& rows) {
    const auto table =
        TabTable::parse("Default Monster Data\t\r\n#\tPicture\tName\r\n" + rows, "MONSTERS.TXT");
    REQUIRE(table.ok());
    return MonsterTable::parse(table.value());
}

// A row of all 33 columns with the given cells 7 (treasure), 16 (bonus) and
// 25 (spell).
std::string rowOf(int number, const std::string& treasure, const std::string& bonus,
                  const std::string& spell) {
    return std::to_string(number) + "\tGoblinA\tGoblin\t3\t\" 2,345 \"\t7\t\" 1,064 \"\t" + treasure +
           "\t0\tY\tMed\tWimp\t4\t150\t80\t\"K,A\"\t" + bonus +
           "\tFire\t2D4+3\tFireAr\t20\tPois\t5\tPois\t30\t" + spell + "\t10\tImm\t0\t25\t5\t15\t0\r\n";
}

} // namespace

TEST_CASE("parseDice reads count, sides and bonus") {
    const auto full = parseDice("12D4+12");
    REQUIRE(full.has_value());
    CHECK(full->count == 12);
    CHECK(full->sides == 4);
    CHECK(full->bonus == 12);
    const auto plain = parseDice("1d6");
    REQUIRE(plain.has_value());
    CHECK(plain->count == 1);
    CHECK(plain->sides == 6);
    CHECK(plain->bonus == 0);
    // A bare number is that many dice of one side (read from the exe).
    const auto bare = parseDice("0");
    REQUIRE(bare.has_value());
    CHECK(bare->count == 0);
    CHECK(bare->sides == 1);
    CHECK_FALSE(parseDice("Arrow").has_value());
}

TEST_CASE("MonsterTable reads a kind's cells as the exe does") {
    const auto table = tableOf(rowOf(5, "5%3D20+L1Bow", "Cursex2", "\"Fire Bolt,M,4\""));
    REQUIRE(table.kinds().size() == 1);
    const auto& kind = table.kinds()[0];
    CHECK(kind.number == 5);
    CHECK(kind.picture == "GoblinA");
    CHECK(kind.name == "Goblin");
    CHECK(kind.level == 3);
    CHECK(kind.hitPoints == 2345);
    CHECK(kind.armorClass == 7);
    CHECK(kind.experience == 1064);
    CHECK(kind.treasure.chance == 5);
    CHECK(kind.treasure.gold.count == 3);
    CHECK(kind.treasure.gold.sides == 20);
    CHECK(kind.treasure.itemLevel == 1);
    CHECK(kind.treasure.itemKind == "Bow");
    CHECK(kind.flies);
    CHECK(kind.move == "Med");
    CHECK(kind.ai == "Wimp");
    CHECK(kind.hostility == 4);
    CHECK(kind.speed == 150);
    CHECK(kind.recovery == 80);
    CHECK(kind.preference == "K,A");
    CHECK(kind.bonus == "Curse");
    CHECK(kind.bonusTimes == 2);
    CHECK(kind.attack.type == "Fire");
    CHECK(kind.attack.damage.count == 2);
    CHECK(kind.attack.damage.sides == 4);
    CHECK(kind.attack.damage.bonus == 3);
    CHECK(kind.attack.missile == "FireAr");
    CHECK(kind.secondAttackPercent == 20);
    CHECK(kind.secondAttack.type == "Pois");
    CHECK(kind.secondAttack.damage.count == 5);
    CHECK(kind.secondAttack.damage.sides == 1);
    CHECK(kind.spellPercent == 30);
    CHECK(kind.spell == "Fire Bolt");
    CHECK(kind.spellMastery == 'M');
    CHECK(kind.spellSkill == 4);
    CHECK(kind.resistances[0] == 10);
    CHECK_FALSE(kind.resistances[1].has_value());
    CHECK(kind.resistances[3] == 25);
    CHECK(kind.resistances[5] == 15);
    CHECK(table.byNumber(5) == &kind);
    CHECK(table.byNumber(6) == nullptr);
}

TEST_CASE("MonsterTable reads the treasure's parts that are there") {
    const auto table = tableOf(rowOf(1, "4D20", "0", "0") + rowOf(2, "0", "0", "0") +
                               rowOf(3, "100D10+L5", "0", "0") + rowOf(4, "10%10D10L2Axe", "0", "0"));
    REQUIRE(table.kinds().size() == 4);
    // Gold without a chance is always given.
    CHECK(table.kinds()[0].treasure.chance == 100);
    CHECK(table.kinds()[0].treasure.gold.count == 4);
    CHECK(table.kinds()[0].treasure.gold.sides == 20);
    CHECK(table.kinds()[0].treasure.itemLevel == 0);
    CHECK(table.kinds()[1].treasure.chance == 0);
    CHECK(table.kinds()[1].treasure.gold.count == 0);
    CHECK(table.kinds()[2].treasure.chance == 100);
    CHECK(table.kinds()[2].treasure.itemLevel == 5);
    CHECK(table.kinds()[2].treasure.itemKind.empty());
    CHECK(table.kinds()[3].treasure.chance == 10);
    CHECK(table.kinds()[3].treasure.itemLevel == 2);
    CHECK(table.kinds()[3].treasure.itemKind == "Axe");
}

TEST_CASE("MonsterTable reads a bonus, its times and no spell") {
    const auto table = tableOf(rowOf(1, "0", "BrkArmor x2", "0") + rowOf(2, "0", "Asleep", "0"));
    REQUIRE(table.kinds().size() == 2);
    CHECK(table.kinds()[0].bonus == "BrkArmor");
    CHECK(table.kinds()[0].bonusTimes == 2);
    CHECK(table.kinds()[1].bonus == "Asleep");
    CHECK(table.kinds()[1].bonusTimes == 1);
    CHECK(table.kinds()[1].spell.empty());
    CHECK(table.kinds()[1].spellSkill == 0);
}

TEST_CASE("MonsterTable stops reading a row at its first empty cell") {
    const auto table = tableOf("7\tGoblinA\tGoblin\t3\t\t9\t100\r\n");
    REQUIRE(table.kinds().size() == 1);
    CHECK(table.kinds()[0].level == 3);
    CHECK(table.kinds()[0].hitPoints == 0);
    CHECK(table.kinds()[0].armorClass == 0);
}
