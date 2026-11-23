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

    const auto inside = npcs.inHouse(92);
    REQUIRE(inside.size() == 2);
    CHECK(inside[1]->name == "Maria");
    CHECK(npcs.inHouse(1).empty());
    CHECK(npcs.inHouse(0).empty());

    REQUIRE(npcs.find(3) != nullptr);
    CHECK(npcs.find(3)->name == "Wilbur");
    CHECK(npcs.find(4) == nullptr);
}
