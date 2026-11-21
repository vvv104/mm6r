// Corpus test: every *.ddm of games.lod parses, and its monsters are of
// existing kinds. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/ddm.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/object_lists.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <ostream>
#include <string>

#include "support/data_path.h"

using mm6r::data::LodArchive;

TEST_CASE("data: every DDM of games.lod parses" * doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath() / "data";
    const auto games = LodArchive::open(dir / "games.lod");
    const auto icons = LodArchive::open(dir / "icons.lod");
    REQUIRE(games.ok());
    REQUIRE(icons.ok());
    const auto list = mm6r::data::unpackDataFile(icons.value().data("dmonlist.bin").value(), "dmonlist.bin");
    REQUIRE(list.ok());
    const auto monsterKinds = mm6r::data::MonsterList::parse(list.value());
    REQUIRE(monsterKinds.ok());

    int maps = 0;
    std::size_t monsters = 0;
    for (const auto& entry : games.value().entries()) {
        const std::string& name = entry.name;
        if (name.size() < 4 || name.substr(name.size() - 4) != ".ddm") {
            continue;
        }
        const auto bytes = mm6r::data::unpackMapEntry(games.value().data(entry), name);
        REQUIRE(bytes.ok());
        const auto state = mm6r::data::parseDdm(bytes.value(), name);
        if (!state) {
            FAIL(state.error().message, " ", state.error().context);
        }
        ++maps;
        CHECK(std::ranges::all_of(state.value().header, [](std::byte b) { return b == std::byte{0}; }));
        CHECK(state.value().chests.size() == 20);
        for (const auto& monster : state.value().monsters) {
            ++monsters;
            CHECK_MESSAGE(monsterKinds.value().byId(monster.kind) != nullptr, monster.name);
        }
        if (name == "oute3.ddm") {
            CHECK(state.value().monsters.size() == 38);
            CHECK(state.value().objects.size() == 42);
        }
    }
    CHECK(maps == 15);
    CHECK(monsters == 266);
}
