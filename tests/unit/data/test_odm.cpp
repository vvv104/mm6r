#include "mm6r/data/odm.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <ostream>
#include <vector>

#include "support/odm_writer.h"

using mm6r::data::OdmFace;
using mm6r::data::OdmMap;
using mm6r::data::OdmModel;

namespace {

// A hut: one model with a square roof face, two decorations, a spawn point.
OdmMap sampleMap() {
    OdmMap map;
    map.name = "village";
    map.fileName = "village.odm";
    map.version = "MM6 Outdoor v1.11";
    map.sky = "sky01";
    map.tileSet = "grass";
    map.tileGroups = {{{0, 90}, {5, 126}, {3, 198}, {22, 774}}};
    map.heights.assign(128 * 128, 0);
    map.tiles.assign(128 * 128, 90);
    map.attributes.assign(128 * 128, 0);
    map.heights[(64 * 128) + 10] = 5;
    map.tiles[3] = 126;

    OdmModel hut;
    hut.name = "Hut";
    hut.name2 = "Hut";
    hut.position = {1024, -512, 160};
    hut.unknown7C = {900, -600, 160, 1100, -400, 400};
    hut.vertices = {{900, -600, 400}, {1100, -600, 400}, {1100, -400, 400}, {900, -400, 400}};
    OdmFace roof;
    roof.normal = {0, 0, 0x10000};
    roof.distance = -400 * 0x10000;
    roof.attributes = 0x100;
    roof.vertices = {0, 1, 2, 3};
    roof.textureU = {0, 200, 200, 0};
    roof.textureV = {0, 0, 200, 200};
    roof.xDisplacements.assign(4, 0);
    roof.yDisplacements.assign(4, 0);
    roof.zDisplacements.assign(4, 0);
    roof.textureDeltaU = 16;
    roof.textureDeltaV = -8;
    roof.bounds = {.minX = 900, .maxX = 1100, .minY = -600, .maxY = -400, .minZ = 400, .maxZ = 400};
    roof.event = 42;
    roof.polygonType = static_cast<std::uint8_t>(mm6r::data::BlvPolygonType::Floor);
    roof.unknown130 = 14;
    roof.texture = "thatch";
    hut.faces = {roof};
    map.models = {hut};

    mm6r::data::BlvDecoration tree;
    tree.position = {-2000, 3000, 0};
    tree.rotation = 512;
    tree.name = "tree19";
    mm6r::data::BlvDecoration start = tree;
    start.name = "Party Start";
    map.decorations = {tree, start};
    map.faceIds = {0, 0, 1};
    map.faceIdCells.assign(128 * 128, 0);
    map.faceIdCells[5] = 2;
    mm6r::data::BlvSpawn spawn;
    spawn.position = {500, 500, 0};
    spawn.radius = 32;
    spawn.kind = 3;
    spawn.index = 2;
    map.spawns = {spawn};
    return map;
}

} // namespace

TEST_CASE("parseOdm reads the header and the terrain") {
    const auto parsed = mm6r::data::parseOdm(mm6r::test::writeOdm(sampleMap()), "village.odm");
    REQUIRE(parsed.ok());
    const auto& map = parsed.value();
    CHECK(map.name == "village");
    CHECK(map.version == "MM6 Outdoor v1.11");
    CHECK(map.sky == "sky01");
    CHECK(map.tileSet == "grass");
    CHECK(map.tileGroups[3][0] == 22);
    CHECK(map.tileGroups[3][1] == 774);
    REQUIRE(map.heights.size() == 128 * 128);
    CHECK(map.heights[(64 * 128) + 10] == 5);
    CHECK(map.tiles[3] == 126);
    CHECK(map.tiles[4] == 90);
    CHECK(map.attributes.size() == 128 * 128);
}

TEST_CASE("parseOdm reads models with their faces") {
    const auto parsed = mm6r::data::parseOdm(mm6r::test::writeOdm(sampleMap()), "village.odm");
    REQUIRE(parsed.ok());
    REQUIRE(parsed.value().models.size() == 1);
    const auto& hut = parsed.value().models[0];
    CHECK(hut.name == "Hut");
    CHECK(hut.position[0] == 1024);
    CHECK(hut.unknown7C[3] == 1100);
    REQUIRE(hut.vertices.size() == 4);
    CHECK(hut.vertices[2][1] == -400);
    REQUIRE(hut.faces.size() == 1);
    const auto& roof = hut.faces[0];
    CHECK(roof.normal[2] == 0x10000);
    CHECK(roof.attributes == 0x100);
    CHECK(roof.vertices == std::vector<std::uint16_t>{0, 1, 2, 3});
    CHECK(roof.textureU[1] == 200);
    CHECK(roof.textureV[2] == 200);
    CHECK(roof.textureDeltaU == 16);
    CHECK(roof.textureDeltaV == -8);
    CHECK(roof.bounds.maxX == 1100);
    CHECK(roof.event == 42);
    CHECK(roof.polygonType == 3);
    CHECK(roof.unknown130 == 14);
    CHECK(roof.texture == "thatch");
}

TEST_CASE("parseOdm reads decorations, the face id grid and spawn points") {
    const auto parsed = mm6r::data::parseOdm(mm6r::test::writeOdm(sampleMap()), "village.odm");
    REQUIRE(parsed.ok());
    const auto& map = parsed.value();
    REQUIRE(map.decorations.size() == 2);
    CHECK(map.decorations[0].name == "tree19");
    CHECK(map.decorations[0].rotation == 512);
    CHECK(map.decorations[1].name == "Party Start");
    CHECK(map.faceIds.size() == 3);
    REQUIRE(map.faceIdCells.size() == 128 * 128);
    CHECK(map.faceIdCells[5] == 2);
    REQUIRE(map.spawns.size() == 1);
    CHECK(map.spawns[0].kind == 3);
    CHECK(map.spawns[0].position[1] == 500);
}

TEST_CASE("parseOdm rejects broken data") {
    auto bytes = mm6r::test::writeOdm(sampleMap());
    auto truncated = bytes;
    truncated.resize(truncated.size() - 1);
    CHECK_FALSE(mm6r::data::parseOdm(truncated, "x.odm").ok());
    auto trailing = bytes;
    trailing.push_back(std::byte{0});
    CHECK_FALSE(mm6r::data::parseOdm(trailing, "x.odm").ok());

    auto badVertex = sampleMap();
    badVertex.models[0].faces[0].vertices[2] = 9;
    CHECK_FALSE(mm6r::data::parseOdm(mm6r::test::writeOdm(badVertex), "x.odm").ok());

    auto badCell = sampleMap();
    badCell.faceIdCells[7] = 3; // past the face ids
    CHECK_FALSE(mm6r::data::parseOdm(mm6r::test::writeOdm(badCell), "x.odm").ok());
}
