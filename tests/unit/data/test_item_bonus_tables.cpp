#include "mm6r/data/item_bonus_tables.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>
#include <string_view>

#include "support/data_path.h"

using mm6r::data::BonusGroup;
using mm6r::data::RandomItemTable;
using mm6r::data::SpecialBonusTable;
using mm6r::data::StandardBonusTable;
using mm6r::data::TabTable;

namespace {

TabTable table(std::string_view text) {
    return TabTable::parse(text, "test").value();
}

std::size_t group(BonusGroup g) {
    return static_cast<std::size_t>(g);
}

} // namespace

TEST_CASE("StandardBonusTable reads the bonuses and their strength by level") {
    const auto parsed = StandardBonusTable::parse(
        table("Standard\r\n\r\n"
              "Bonus Stat\tOf Name\tArm\tShld\tHelm\tBelt\tCape\tGaunt\tBoot\tRing\tAmul\r\n"
              "\t\t\t\r\n"
              "Might\tof Might\t5\t0\t10\t10\t10\t10\t5\t10\t11\r\n"
              "Luck\tof Luck\t5\t1\t10\t10\t10\t10\t10\t10\t10\r\n"
              "\r\n"
              "\t\t115\t70\r\n"
              "\tlvl\tmin\tmax\r\n"
              "\t1\t0\t0\r\n"
              "\t6\t15\t25\r\n"));
    REQUIRE(parsed.bonuses.size() == 2);
    CHECK(parsed.bonuses[0].statistic == "Might");
    CHECK(parsed.bonuses[0].suffix == "of Might");
    CHECK(parsed.bonuses[0].chance[group(BonusGroup::Armor)] == 5);
    CHECK(parsed.bonuses[0].chance[group(BonusGroup::Amulet)] == 11);
    CHECK(parsed.bonuses[0].chance[group(BonusGroup::Weapon1)] == 0);
    CHECK(parsed.bonuses[1].chance[group(BonusGroup::Shield)] == 1);
    CHECK(parsed.ranges[5].minimum == 15);
    CHECK(parsed.ranges[5].maximum == 25);
    CHECK(parsed.ranges[1].maximum == 0);
}

TEST_CASE("SpecialBonusTable reads the rows that have a level") {
    const auto parsed = SpecialBonusTable::parse(
        table("Bonus Stat\tName "
              "Add\tW1\tW2\tMiss\tArm\tShld\tHelm\tBelt\tCape\tGaunt\tBoot\tRing\tAmul\tValue\tLvl\r\n"
              "\r\n"
              " +10 to all.\tof The Gods\t5\t5\t5\t10\t10\t10\t10\t10\t10\t10\t10\t12\t3000\tD\tnote\r\n"
              "Cold.\tof Cold\t20\t20\t20\t0\t0\t0\t0\t0\t0\t0\t0\t0\tX 2\tA\r\n"
              "Treasure Level\tIf treasure Level = 3 add all A and B\r\n"
              "A= 3 to 4\tIf treasure Level = 4\r\n"
              "D= 5 to 6\r\n"));
    REQUIRE(parsed.bonuses.size() == 2);
    CHECK(parsed.bonuses[0].suffix == "of The Gods");
    CHECK(parsed.bonuses[0].description == "+10 to all.");
    CHECK(parsed.bonuses[0].chance[group(BonusGroup::Amulet)] == 12);
    CHECK(parsed.bonuses[0].value == "3000");
    CHECK(parsed.bonuses[0].worth == 3000);
    CHECK(parsed.bonuses[1].worth == 2); // "X 2"
    CHECK(parsed.bonuses[0].level == 'D');
    CHECK(parsed.bonuses[1].chance[group(BonusGroup::Missile)] == 20);
    CHECK(parsed.levels[0].minimum == 3);
    CHECK(parsed.levels[0].maximum == 4);
    CHECK(parsed.levels[3].maximum == 6);
    CHECK(parsed.levels[1].maximum == 0);
}

TEST_CASE("RandomItemTable reads the chances of items and of bonuses") {
    const auto parsed = RandomItemTable::parse(table("Random\r\n"
                                                     "\t\tChance By Level\r\n"
                                                     "Item #\tPic File\t1\t2\t3\t4\t5\t6\r\n"
                                                     "0\t\t\t\r\n"
                                                     "1\tLongsword1\t5\t5\t2\t0\t0\t0\r\n"
                                                     "2\tLongsword2\t0\t10\t5\t2\t0\t0\r\n"
                                                     "\r\n"
                                                     "\t\t437\t827\r\n"
                                                     "Bonus chance by level %\t\t1\t2\t3\t4\t5\t6\r\n"
                                                     "\tStandard\t0\t40\t40\t40\t40\t75\r\n"
                                                     "\tSpecial\t0\t0\t10\t15\t20\t25\r\n"
                                                     "Weapons\tSpecial %\t0\t0\t10\t20\t30\t50\r\n"));
    REQUIRE(parsed.items.size() == 2);
    CHECK(parsed.items[1].number == 2);
    CHECK(parsed.items[1].chance[1] == 10);
    CHECK(parsed.standardChance[5] == 75);
    CHECK(parsed.specialChance[2] == 10);
    CHECK(parsed.weaponSpecialChance[5] == 50);
}

TEST_CASE("data: the item bonus tables of MM6" * doctest::skip(!mm6r::test::hasData())) {
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto read = [&](const char* name) {
        const auto bytes = mm6r::data::unpackDataFile(icons.value().data(name).value(), name);
        return TabTable::parse(std::string_view(reinterpret_cast<const char*>(bytes.value().data()),
                                                bytes.value().size()),
                               name)
            .value();
    };
    const auto standard = StandardBonusTable::parse(read("stditems.txt"));
    CHECK(standard.bonuses.size() == 14);
    CHECK(standard.ranges[0].maximum == 0);
    CHECK(standard.ranges[5].maximum > standard.ranges[4].maximum);
    const auto special = SpecialBonusTable::parse(read("spcitems.txt"));
    CHECK(special.bonuses.size() == 59);
    const auto random = RandomItemTable::parse(read("rnditems.txt"));
    CHECK(random.items.size() > 300);
    CHECK(random.weaponSpecialChance[5] > 0);
}
