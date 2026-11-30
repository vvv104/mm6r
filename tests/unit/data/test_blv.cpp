#include "mm6r/data/blv.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

#include "support/blv_writer.h"
#include "support/lod_builder.h"

using mm6r::data::BlvFace;
using mm6r::data::BlvMap;
using mm6r::data::parseBlv;

namespace {

// Two sectors joined by a portal: sector 1 has a floor quad and a portal
// face; one decoration, light, BSP node, spawn and outline.
BlvMap sampleMap() {
    BlvMap map;
    map.doorDataSize = 0;
    map.vertices = {{.x = 0, .y = 0, .z = 0},
                    {.x = 512, .y = 0, .z = 0},
                    {.x = 512, .y = 512, .z = 0},
                    {.x = 0, .y = 512, .z = 0},
                    {.x = 0, .y = 0, .z = 256}};

    BlvFace floor;
    floor.normal = {0, 0, 0x10000};
    floor.attributes = 0x100;
    floor.extra = 0;
    floor.sector = 1;
    floor.bounds = {.minX = 0, .maxX = 512, .minY = 0, .maxY = 512, .minZ = 0, .maxZ = 0};
    floor.polygonType = static_cast<std::uint8_t>(mm6r::data::BlvPolygonType::Floor);
    floor.vertices = {0, 1, 2, 3};
    floor.xDisplacements = {0, 0, 0, 0};
    floor.yDisplacements = {0, 0, 0, 0};
    floor.zDisplacements = {0, 0, 0, 0};
    floor.textureU = {0, 128, 128, 0};
    floor.textureV = {0, 0, 128, 128};
    floor.texture = "t1fl1";

    BlvFace portal;
    portal.normal = {0x10000, 0, 0};
    portal.distance = -512 * 0x10000;
    portal.attributes = BlvFace::kPortal;
    portal.extra = 1;
    portal.sector = 1;
    portal.backSector = 2;
    portal.polygonType = static_cast<std::uint8_t>(mm6r::data::BlvPolygonType::Wall);
    portal.vertices = {1, 2, 4};
    portal.xDisplacements = {1, 2, 3};
    portal.yDisplacements = {4, 5, 6};
    portal.zDisplacements = {7, 8, 9};
    portal.textureU = {0, 0, 0};
    portal.textureV = {0, 0, 0};
    portal.texture = "none";
    map.faces = {floor, portal};

    map.faceExtras.resize(2);
    map.faceExtras[0].face = 0;
    map.faceExtras[0].textureDeltaU = -12;
    map.faceExtras[0].textureDeltaV = 34;
    map.faceExtras[0].event = 7;
    map.faceExtras[1].face = 1;
    map.faceExtras[1].name = "x";

    map.sectors.resize(3); // sector 0 is unused in MM6 maps, as here
    auto& room = map.sectors[1];
    room.flags = 8;
    room.floors = {0};
    room.portals = {1};
    room.faces = {0, 1};
    room.nonBspFaceCount = 2;
    room.decorations = {0};
    room.lights = {0};
    room.unknown5C = {-30000, 0, 0};
    room.darkness = 16;
    room.unknown64 = {252, 0};
    room.bounds = {.minX = 0, .maxX = 512, .minY = 0, .maxY = 512, .minZ = 0, .maxZ = 256};
    map.sectors[2].portals = {1};

    map.doorCount = 200;
    map.decorations.push_back({.description = 0,
                               .flags = 1,
                               .position = {100, 200, 30},
                               .rotation = 512,
                               .unknown14 = {256, 0, 0, 5},
                               .name = "Torch01"});
    map.lights.push_back({.position = {10, 20, 30}, .flags = 0, .brightness = 31, .radius = 256});
    map.bspNodes.push_back({.front = -1, .back = -1, .coplanarOffset = 0, .coplanarCount = 2});
    map.spawns.push_back(
        {.position = {-2560, 5416, 224}, .radius = 32, .kind = 3, .index = 2, .attributes = 0});
    map.outlines.push_back({.vertex1 = 0, .vertex2 = 1, .face1 = 0, .face2 = 1, .z = 0, .flags = 0});
    return map;
}

} // namespace

TEST_CASE("parseBlv reads every section of a map") {
    const auto parsed = parseBlv(mm6r::test::writeBlv(sampleMap()), "test.blv");
    if (!parsed) {
        FAIL(parsed.error().message, " ", parsed.error().context);
    }
    const BlvMap& map = parsed.value();

    REQUIRE(map.vertices.size() == 5);
    CHECK(map.vertices[2].x == 512);
    CHECK(map.vertices[4].z == 256);

    REQUIRE(map.faces.size() == 2);
    const auto& floor = map.faces[0];
    CHECK(floor.normal[2] == 0x10000);
    CHECK(floor.attributes == 0x100);
    CHECK(floor.sector == 1);
    CHECK(floor.bounds.maxY == 512);
    CHECK(floor.polygonType == 3);
    CHECK(floor.vertices == std::vector<std::uint16_t>{0, 1, 2, 3});
    CHECK(floor.textureU == std::vector<std::int16_t>{0, 128, 128, 0});
    CHECK(floor.textureV == std::vector<std::int16_t>{0, 0, 128, 128});
    CHECK(floor.texture == "t1fl1");
    CHECK_FALSE(floor.portal());

    const auto& portal = map.faces[1];
    CHECK(portal.portal());
    CHECK(portal.distance == -512 * 0x10000);
    CHECK(portal.backSector == 2);
    CHECK(portal.vertices == std::vector<std::uint16_t>{1, 2, 4});
    CHECK(portal.xDisplacements == std::vector<std::int16_t>{1, 2, 3});
    CHECK(portal.zDisplacements == std::vector<std::int16_t>{7, 8, 9});

    REQUIRE(map.faceExtras.size() == 2);
    CHECK(map.faceExtras[0].textureDeltaU == -12);
    CHECK(map.faceExtras[0].textureDeltaV == 34);
    CHECK(map.faceExtras[0].event == 7);
    CHECK(map.faceExtras[1].face == 1);
    CHECK(map.faceExtras[1].name == "x");

    REQUIRE(map.sectors.size() == 3);
    const auto& room = map.sectors[1];
    CHECK(room.flags == 8);
    CHECK(room.floors == std::vector<std::uint16_t>{0});
    CHECK(room.portals == std::vector<std::uint16_t>{1});
    CHECK(room.faces == std::vector<std::uint16_t>{0, 1});
    CHECK(room.nonBspFaceCount == 2);
    CHECK(room.decorations == std::vector<std::uint16_t>{0});
    CHECK(room.lights == std::vector<std::uint16_t>{0});
    CHECK(room.unknown5C[0] == -30000);
    CHECK(room.darkness == 16);
    CHECK(room.unknown64[0] == 252);
    CHECK(room.bounds.maxZ == 256);
    CHECK(map.sectors[2].portals == std::vector<std::uint16_t>{1});

    CHECK(map.doorCount == 200);
    REQUIRE(map.decorations.size() == 1);
    CHECK(map.decorations[0].name == "Torch01");
    CHECK(map.decorations[0].position[1] == 200);
    CHECK(map.decorations[0].rotation == 512);
    CHECK(map.decorations[0].unknown14[0] == 256);
    CHECK(map.decorations[0].unknown14[3] == 5);
    REQUIRE(map.lights.size() == 1);
    CHECK(map.lights[0].position[2] == 30);
    CHECK(map.lights[0].brightness == 31);
    CHECK(map.lights[0].radius == 256);
    REQUIRE(map.bspNodes.size() == 1);
    CHECK(map.bspNodes[0].coplanarCount == 2);
    REQUIRE(map.spawns.size() == 1);
    CHECK(map.spawns[0].position[0] == -2560);
    CHECK(map.spawns[0].kind == 3);
    REQUIRE(map.outlines.size() == 1);
    CHECK(map.outlines[0].face2 == 1);
}

TEST_CASE("parseBlv keeps faces stored without vertices empty") {
    auto map = sampleMap();
    BlvFace empty;
    empty.sector = 1;
    empty.texture = "junk";
    map.faces.push_back(empty);
    // The original stores one garbage id for such faces.
    auto bytes = mm6r::test::writeBlv(map);
    const auto parsed = parseBlv(bytes, "test.blv");
    REQUIRE(parsed.ok());
    REQUIRE(parsed.value().faces.size() == 3);
    CHECK(parsed.value().faces[2].vertices.empty());
    CHECK(parsed.value().faces[2].texture == "junk");
}

TEST_CASE("parseBlv rejects truncated and oversized data") {
    auto bytes = mm6r::test::writeBlv(sampleMap());
    auto truncated = bytes;
    truncated.pop_back();
    CHECK_FALSE(parseBlv(truncated, "test.blv").ok());
    auto trailing = bytes;
    trailing.push_back(std::byte{0});
    CHECK_FALSE(parseBlv(trailing, "test.blv").ok());
    CHECK_FALSE(parseBlv(std::vector<std::byte>(100), "test.blv").ok());
}

TEST_CASE("parseBlv rejects section sizes that disagree with the header") {
    auto bytes = mm6r::test::writeBlv(sampleMap());
    mm6r::test::LodBuilder::write32(bytes, 104, 2); // face data size
    CHECK_FALSE(parseBlv(bytes, "test.blv").ok());
}

TEST_CASE("parseBlv rejects ids outside their tables") {
    {
        auto map = sampleMap();
        map.faces[0].vertices[1] = 99;
        CHECK_FALSE(parseBlv(mm6r::test::writeBlv(map), "test.blv").ok());
    }
    {
        auto map = sampleMap();
        map.faces[1].extra = 5;
        CHECK_FALSE(parseBlv(mm6r::test::writeBlv(map), "test.blv").ok());
    }
    {
        auto map = sampleMap();
        map.faces[1].backSector = 3;
        CHECK_FALSE(parseBlv(mm6r::test::writeBlv(map), "test.blv").ok());
    }
    {
        auto map = sampleMap();
        map.sectors[1].walls = {2};
        CHECK_FALSE(parseBlv(mm6r::test::writeBlv(map), "test.blv").ok());
    }
    {
        auto map = sampleMap();
        map.sectors[1].lights = {1};
        CHECK_FALSE(parseBlv(mm6r::test::writeBlv(map), "test.blv").ok());
    }
    {
        auto map = sampleMap();
        map.sectors[1].decorations = {1};
        CHECK_FALSE(parseBlv(mm6r::test::writeBlv(map), "test.blv").ok());
    }
}
