#include "mm6r/data/map_stats.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>

using mm6r::data::MapStats;
using mm6r::data::TabTable;

TEST_CASE("MapStats reads the name and file of every map row") {
    const auto table = TabTable::parse("\tMap Stats\t\r\n"
                                       "#\tName\tFile name\t#\r\n"
                                       "1\tGreen Hills\tOutA1.Odm\t0\r\n"
                                       "2\tOld Cellar\tD07.Blv\t0\r\n"
                                       "\t\t\t\r\n",
                                       "MapStats.txt");
    REQUIRE(table.ok());
    const auto stats = MapStats::parse(table.value());
    REQUIRE(stats.maps().size() == 2);
    CHECK(stats.maps()[0].name == "Green Hills");
    CHECK(stats.maps()[1].file == "D07.Blv");
    CHECK(stats.nameOf("d07.blv") == "Old Cellar");
    CHECK(stats.nameOf("OUTA1.ODM") == "Green Hills");
    CHECK_FALSE(stats.nameOf("outa2.odm").has_value());
}

TEST_CASE("MapStats reads the days after which a map is made anew") {
    const auto table = TabTable::parse("#\tName\tFile name\tReset\tFirst\tRefil\r\n"
                                       "1\tGreen Hills\tOutA1.Odm\t0\t0\t224\r\n",
                                       "MapStats.txt");
    REQUIRE(table.ok());
    const auto stats = MapStats::parse(table.value());
    CHECK(stats.refillDaysOf("outa1.odm") == 224);
    CHECK_FALSE(stats.refillDaysOf("outa2.odm").has_value());
}

TEST_CASE("MapStats reads the treasure level of a map") {
    const auto table = TabTable::parse("#\tName\tFile name\tReset\tFirst\tRefil\tLock\tTrap\tTres\r\n"
                                       "1\tGreen Hills\tOutA1.Odm\t0\t0\t224\t8\t9\t6\r\n",
                                       "MapStats.txt");
    REQUIRE(table.ok());
    const auto stats = MapStats::parse(table.value());
    CHECK(stats.treasureLevelOf("OUTA1.ODM") == 6);
    REQUIRE(stats.find("outa1.odm") != nullptr);
    CHECK(stats.find("outa1.odm")->lock == 8);
    CHECK(stats.find("outa1.odm")->trapDice == 9);
    CHECK_FALSE(stats.treasureLevelOf("outa2.odm").has_value());
}

TEST_CASE("MapStats reads the encounters and the three monsters of a map") {
    const auto table =
        TabTable::parse("#\tName\tFile name\tReset\tFirst\tRefil\tLock\tTrap\tTres\tEnc\tM1\tM2\tM3\r\n"
                        "1\tGreen Hills\tOutA1.Odm\t0\t0\t224\t8\t9\t6\t40\t50\t30\t20\t"
                        "Imp\tLittle Imp\t3\t 2-4\tWisp\tWisp\t5\t 1-1\t0\t0\t1\t 1-4\t5\r\n",
                        "MapStats.txt");
    REQUIRE(table.ok());
    const auto stats = MapStats::parse(table.value());
    const auto* map = stats.find("OUTA1.ODM");
    REQUIRE(map != nullptr);
    CHECK(map->encounterPercent == 40);
    CHECK(map->monsters[0].percent == 50);
    CHECK(map->monsters[0].picture == "Imp");
    CHECK(map->monsters[0].difficulty == 3);
    CHECK(map->monsters[0].least == 2);
    CHECK(map->monsters[0].most == 4);
    CHECK(map->monsters[1].percent == 30);
    CHECK(map->monsters[1].picture == "Wisp");
    CHECK(map->monsters[1].least == 1);
    CHECK(map->monsters[1].most == 1);
    CHECK(map->monsters[2].percent == 20);
    CHECK(map->monsters[2].picture == "0");
    CHECK(stats.find("outa2.odm") == nullptr);
}

TEST_CASE("MapStats reads the music track of a map, 0 where it has none") {
    std::string row = "1\tGreen Hills\tOutA1.Odm";
    std::string bare = "2\tOld Cellar\tD07.Blv";
    for (int column = 3; column < 25; ++column) {
        row += "\t0";
        bare += "\t0";
    }
    row += "\t7\tSomeone\r\n";
    bare += "\t\tSomeone\r\n";
    const auto table = TabTable::parse(row + bare, "MapStats.txt");
    REQUIRE(table.ok());
    const auto stats = MapStats::parse(table.value());
    REQUIRE(stats.find("outa1.odm") != nullptr);
    CHECK(stats.find("outa1.odm")->track == 7);
    REQUIRE(stats.find("d07.blv") != nullptr);
    CHECK(stats.find("d07.blv")->track == 0);
}
