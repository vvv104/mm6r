// Corpus test: every *.dlv of games.lod parses with its *.blv. Needs
// MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/blv.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"

#include <doctest/doctest.h>

#include <string>

#include "support/data_path.h"

using mm6r::data::LodArchive;

TEST_CASE("data: every DLV of games.lod parses with its BLV" * doctest::skip(!mm6r::test::hasData())) {
    const auto games = LodArchive::open(*mm6r::test::dataPath() / "data" / "games.lod");
    REQUIRE(games.ok());

    int maps = 0;
    for (const auto& entry : games.value().entries()) {
        const std::string& name = entry.name;
        if (name.size() < 4 || name.substr(name.size() - 4) != ".blv") {
            continue;
        }
        const std::string stem = name.substr(0, name.size() - 4);
        const auto blvBytes = mm6r::data::unpackMapEntry(games.value().data(entry), name);
        REQUIRE(blvBytes.ok());
        const auto geometry = mm6r::data::parseBlv(blvBytes.value(), name);
        REQUIRE(geometry.ok());

        const auto dlvEntry = games.value().data(stem + ".dlv");
        REQUIRE(dlvEntry.ok());
        const auto dlvBytes = mm6r::data::unpackMapEntry(dlvEntry.value(), stem + ".dlv");
        REQUIRE(dlvBytes.ok());
        const auto state = mm6r::data::parseDlv(dlvBytes.value(), geometry.value(), stem + ".dlv");
        if (!state) {
            FAIL(state.error().message, " ", state.error().context);
        }
        ++maps;

        CHECK(state.value().doors.size() == geometry.value().doorCount);
        // Door offsets are the BLV positions of the door vertices.
        for (const auto& door : state.value().doors) {
            REQUIRE(door.xOffsets.size() == door.vertices.size());
            for (std::size_t i = 0; i < door.vertices.size(); ++i) {
                const auto& vertex = geometry.value().vertices[door.vertices[i]];
                CHECK(door.xOffsets[i] == vertex.x);
                CHECK(door.yOffsets[i] == vertex.y);
                CHECK(door.zOffsets[i] == vertex.z);
            }
        }
        if (stem == "d01") {
            CHECK(state.value().chests.size() == 20);
            CHECK(state.value().monsters.empty());
            // Goblinwatch's first chest holds its code and two random items of level 1.
            const auto slots = mm6r::data::chestItems(state.value().chests[1]);
            CHECK(slots.size() == 140);
            CHECK(std::vector<std::int32_t>(slots.begin(), slots.begin() + 4) ==
                  std::vector<std::int32_t>{543, -1, -1, 0});
        }
        // Every item is one of ITEMS.TXT (1..580) or a random one of a
        // treasure level (-1..-6), or none.
        for (const auto& chest : state.value().chests) {
            for (const auto item : mm6r::data::chestItems(chest)) {
                CHECK(((item >= 0 && item <= 580) || (item >= -6 && item <= -1)));
            }
        }
        for (const auto& object : state.value().objects) {
            CHECK(object.item >= 1);
            CHECK(object.item <= 580);
        }
        if (stem == "cd2") {
            REQUIRE_FALSE(state.value().objects.empty());
            CHECK(state.value().objects[0].kind == 70);
            CHECK(state.value().objects[0].item == 397);
        }
    }
    CHECK(maps == 52);
}
