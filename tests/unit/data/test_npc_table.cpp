#include "mm6r/data/npc_table.h"

#include <doctest/doctest.h>

#include <ostream>

using mm6r::data::NpcTable;
using mm6r::data::TabTable;

TEST_CASE("NpcTable reads the people of NPCdata.txt and finds them by house") {
    const auto table = TabTable::parse("NPC Data\tUnter\r\n#\tName\tPic\r\n"
                                       "1\tAndover\t81\t0\t0\t0\t92\t74\t0\t0\t1\t296\t0\tnotes\r\n"
                                       "2\tMaria\t126\t0\t0\t0\t92\t48\t0\t1\t8\t0\t0\t\r\n"
                                       "3\tWilbur\t553\t0\t0\t0\t154\t0\t0\t0\t9\t13\t0\t\r\n",
                                       "NPCdata.txt");
    REQUIRE(table.ok());
    const auto npcs = NpcTable::parse(table.value());
    REQUIRE(npcs.npcs().size() == 3);
    const auto& andover = npcs.npcs()[0];
    CHECK(andover.name == "Andover");
    CHECK(andover.picture == 81);
    CHECK(andover.house == 92);
    CHECK(andover.profession == 74);
    CHECK(andover.events[0] == 1);
    CHECK(andover.events[1] == 296);
    CHECK(andover.events[2] == 0);
    CHECK_FALSE(andover.joins);
    CHECK_FALSE(andover.news);
    CHECK(npcs.npcs()[1].news);

    const auto inside = npcs.inHouse(92);
    REQUIRE(inside.size() == 2);
    CHECK(inside[1]->name == "Maria");
    CHECK(npcs.inHouse(1).empty());
    CHECK(npcs.inHouse(0).empty());

    REQUIRE(npcs.find(3) != nullptr);
    CHECK(npcs.find(3)->name == "Wilbur");
    CHECK(npcs.find(4) == nullptr);
}

TEST_CASE("ProfessionTable reads npcprof.txt: the cost of hiring and the words") {
    const auto table = mm6r::data::TabTable::parse(
        "\t\t\t\t\t\t\t\r\n#\tProfessions\tChance\tCost/w\tPersonality\tAction Text\tBenefit\tJoin\r\n"
        "1\tSmith\t10\t200\tMerchant\t\tUnlimited weapon repair.\tI'll join you for 200 gold and %17 "
        "percent.\r\n"
        "6\tTracker\t10\t200\tAdventurer\t\tTwo days faster.\tI know shortcuts.\r\n",
        "npcprof.txt");
    REQUIRE(table.ok());
    const auto professions = mm6r::data::ProfessionTable::parse(table.value());
    REQUIRE(professions.professions().size() == 2);
    const auto* smith = professions.find(1);
    REQUIRE(smith != nullptr);
    CHECK(smith->name == "Smith");
    CHECK(smith->chance == 10);
    CHECK(smith->joinCost == 200);
    CHECK(smith->benefit == "Unlimited weapon repair.");
    CHECK(smith->joinText == "I'll join you for 200 gold and %17 percent.");
    CHECK(professions.find(2) == nullptr);

    auto withTalk = professions;
    const auto talk =
        mm6r::data::TabTable::parse("Day of Week Profession Text\r\n#\t\tSunday topic\tSunday text\r\n"
                                    "6\tTracker\tRest\tA day off.\tMonday\tBack to work.\r\n",
                                    "PROFTEXT.txt");
    REQUIRE(talk.ok());
    withTalk.addTalk(talk.value());
    CHECK(withTalk.find(6)->talk[0] == std::pair<std::string, std::string>{"Rest", "A day off."});
    CHECK(withTalk.find(6)->talk[1].first == "Monday");
    CHECK(withTalk.find(1)->talk[0].first.empty());
}
