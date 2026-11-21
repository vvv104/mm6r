#include "mm6r/data/odm.h"
#include "mm6r/data/tile_table.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string_view>
#include <vector>

#include "support/lod_builder.h"

using mm6r::data::TileTable;
using mm6r::test::LodBuilder;

namespace {

std::vector<std::byte> tiles() {
    std::vector<std::byte> out(4 + (3 * 26));
    LodBuilder::write32(out, 0, 3);
    const auto put = [&out](std::size_t i, std::string_view name, std::uint16_t set, std::uint16_t section,
                            std::uint16_t attributes) {
        const std::size_t at = 4 + (26 * i);
        for (std::size_t c = 0; c < name.size(); ++c) {
            out[at + c] = static_cast<std::byte>(name[c]);
        }
        LodBuilder::write16(out, at + 20, set);
        LodBuilder::write16(out, at + 22, section);
        LodBuilder::write16(out, at + 24, attributes);
    };
    put(0, "pending", 255, 255, 64);
    put(1, "grass", 0, 0, 0);
    put(2, "water", 5, 1, 2);
    return out;
}

} // namespace

TEST_CASE("TileTable reads tiles") {
    const auto table = TileTable::parse(tiles());
    REQUIRE(table.ok());
    const auto entries = table.value().entries();
    REQUIRE(entries.size() == 3);
    CHECK(entries[1].texture == "grass");
    CHECK(entries[2].texture == "water");
    CHECK(entries[2].tileSet == 5);
    CHECK(entries[2].section == 1);
    CHECK(entries[2].attributes == 2);

    auto bytes = tiles();
    bytes.pop_back();
    CHECK_FALSE(TileTable::parse(bytes).ok());
}

TEST_CASE("terrainTileIndex maps tile values through the tile groups") {
    mm6r::data::OdmMap map;
    map.tileGroups = {{{0, 90}, {5, 126}, {3, 198}, {22, 774}}};
    CHECK(mm6r::data::terrainTileIndex(map, 7) == 7);
    CHECK(mm6r::data::terrainTileIndex(map, 90) == 90);
    CHECK(mm6r::data::terrainTileIndex(map, 125) == 125);
    CHECK(mm6r::data::terrainTileIndex(map, 126) == 126);
    CHECK(mm6r::data::terrainTileIndex(map, 162) == 198);
    CHECK(mm6r::data::terrainTileIndex(map, 198) == 774);
    CHECK(mm6r::data::terrainTileIndex(map, 255) == 831); // the last group runs on

    map.tileGroups = {{{6, 162}, {5, 126}, {6, 162}, {22, 774}}};
    CHECK(mm6r::data::terrainTileIndex(map, 91) == 163);
}
