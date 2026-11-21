// Corpus test: every *.odm of games.lod parses to its last byte. Needs
// MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/odm.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>

#include "support/data_path.h"

using mm6r::data::LodArchive;

TEST_CASE("data: every ODM of games.lod parses" * doctest::skip(!mm6r::test::hasData())) {
    const auto games = LodArchive::open(*mm6r::test::dataPath() / "data" / "games.lod");
    REQUIRE(games.ok());

    int maps = 0;
    std::size_t models = 0;
    std::size_t faces = 0;
    for (const auto& entry : games.value().entries()) {
        const std::string& name = entry.name;
        if (name.size() < 4 || name.substr(name.size() - 4) != ".odm") {
            continue;
        }
        const auto bytes = mm6r::data::unpackMapEntry(games.value().data(entry), name);
        REQUIRE(bytes.ok());
        const auto map = mm6r::data::parseOdm(bytes.value(), name);
        if (!map) {
            FAIL(map.error().message, " ", map.error().context);
        }
        ++maps;
        CHECK(map.value().version == "MM6 Outdoor v1.11");
        for (const auto& model : map.value().models) {
            ++models;
            CHECK(model.bspNodes.empty());
            faces += model.faces.size();
        }
        if (name == "oute3.odm") { // the starting area
            CHECK(map.value().sky == "plansky2");
            CHECK(map.value().tileSet == "grastyl");
            CHECK(map.value().models.size() == 85);
            CHECK(map.value().decorations.size() == 478);
            CHECK(map.value().spawns.size() == 56);
        }
    }
    CHECK(maps == 15);
    INFO(models, " models, ", faces, " faces");
    CHECK(models > 900);
}
