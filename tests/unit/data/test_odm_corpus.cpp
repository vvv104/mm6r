// Corpus test: every *.odm of games.lod parses to its last byte. Needs
// MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/odm.h"
#include "mm6r/data/tile_table.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>
#include <vector>

#include "support/data_path.h"

using mm6r::data::LodArchive;

TEST_CASE("data: every ODM of games.lod parses" * doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath() / "data";
    const auto games = LodArchive::open(dir / "games.lod");
    const auto icons = LodArchive::open(dir / "icons.lod");
    const auto bitmaps = LodArchive::open(dir / "BITMAPS.LOD");
    REQUIRE(games.ok());
    REQUIRE(icons.ok());
    REQUIRE(bitmaps.ok());
    const auto tileBytes = mm6r::data::unpackDataFile(icons.value().data("dtile.bin").value(), "dtile.bin");
    REQUIRE(tileBytes.ok());
    const auto tiles = mm6r::data::TileTable::parse(tileBytes.value());
    REQUIRE(tiles.ok());
    CHECK(tiles.value().entries().size() == 882);
    // Which tiles have a texture, looked up once a tile, not once a cell.
    std::vector<bool> textured;
    for (const auto& tile : tiles.value().entries()) {
        textured.push_back(bitmaps.value().find(tile.texture) != nullptr);
    }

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
        // Every cell's tile exists and has a texture.
        std::size_t badCells = 0;
        for (const auto value : map.value().tiles) {
            const auto index = mm6r::data::terrainTileIndex(map.value(), value);
            if (index >= textured.size() || !textured[index]) {
                ++badCells;
            }
        }
        CHECK_MESSAGE(badCells == 0, name);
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
