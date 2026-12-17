#include "mm6r/data/dlv.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

#include "support/dlv_writer.h"

using mm6r::data::BlvMap;
using mm6r::data::DlvDoor;
using mm6r::data::DlvMap;
using mm6r::data::parseDlv;

TEST_CASE("dlvSeenOutlines reads the outlines seen from byte 8 of the header, high bit first") {
    std::array<std::byte, 883> header{};
    header[0] = std::byte{0xFF};   // not outlines
    header[8] = std::byte{0x80};   // outline 0
    header[9] = std::byte{0x01};   // outline 15
    header[882] = std::byte{0x01}; // the last
    const auto seen = mm6r::data::dlvSeenOutlines(header);
    REQUIRE(seen.size() == 7000);
    CHECK(seen[0]);
    CHECK_FALSE(seen[1]);
    CHECK(seen[15]);
    CHECK(seen[6999]);
    std::size_t set = 0;
    for (const bool outline : seen) {
        set += outline ? 1 : 0;
    }
    CHECK(set == 3);
}

namespace {

// Geometry the state refers to: 4 vertices, 2 faces, 2 sectors, 2 doors.
BlvMap geometry(std::uint32_t doorDataSize) {
    BlvMap map;
    map.vertices.resize(4);
    map.faces.resize(2);
    map.sectors.resize(2);
    map.doorCount = 2;
    map.doorDataSize = doorDataSize;
    return map;
}

DlvMap sampleState() {
    DlvMap map;
    map.monsters.resize(1);
    map.monsters[0].name = "Lord Tantalus";
    map.monsters[0].raw[100] = std::byte{7};
    map.monsters[0].hitPoints = 120;
    map.monsters[0].kind = 96;
    map.monsters[0].hostility = 4;
    map.monsters[0].aiState = 5;
    map.monsters[0].carried = 481;
    map.monsters[0].radius = 40;
    map.monsters[0].height = 180;
    map.monsters[0].position = {-1400, 1488, -24};
    map.monsters[0].yaw = 512;
    map.monsters[0].sector = 9;
    map.monsters[0].startPosition = {-1400, 1488, -20};
    map.objects.resize(1);
    // A book (kind 70, record 49 of dobjlist.bin) at (-15488, 17024, 600) in
    // sector 191, holding item 397.
    auto& raw = map.objects[0].raw;
    const auto put = [&raw](std::size_t at, std::uint32_t value, std::size_t size) {
        for (std::size_t i = 0; i < size; ++i) {
            raw[at + i] = static_cast<std::byte>((value >> (8U * i)) & 0xFFU);
        }
    };
    put(0, 70, 2);
    put(2, 49, 2);
    put(4, static_cast<std::uint32_t>(-15488), 4);
    put(8, 17024, 4);
    put(12, 600, 4);
    put(28, 191, 2);
    put(36, 397, 4);
    put(99, 9, 1);
    map.chests.resize(1);
    map.chests[0].type = 7;
    map.chests[0].flags = 1;
    map.chests[0].items[0] = std::byte{0x2A};
    // Slot 2: a random item of level 1 (-1).
    for (std::size_t i = 0; i < 4; ++i) {
        map.chests[0].items[(std::size_t{2} * 28) + i] = std::byte{0xFF};
    }
    map.chests[0].inventory[5] = -3;

    DlvDoor lift;
    lift.id = 4;
    lift.direction = {0, 0, 0x10000};
    lift.moveLength = 250;
    lift.openSpeed = 85;
    lift.closeSpeed = 85;
    lift.state = 2;
    lift.vertices = {1, 3};
    lift.faces = {0};
    lift.sectors = {1};
    lift.textureDeltaU = {16};
    lift.textureDeltaV = {-16};
    lift.xOffsets = {10, 30};
    lift.yOffsets = {11, 31};
    lift.zOffsets = {12, 32};
    map.doors = {lift, DlvDoor{}};
    map.eventVariables[0] = std::byte{1};
    map.time[55] = std::byte{2};
    return map;
}

} // namespace

TEST_CASE("parseDlv reads monsters, objects, chests and doors") {
    const auto state = sampleState();
    const auto bytes = mm6r::test::writeDlv(state);
    const auto parsed = parseDlv(bytes, geometry(mm6r::test::dlvDoorDataSize(state.doors)), "test.dlv");
    if (!parsed) {
        FAIL(parsed.error().message, " ", parsed.error().context);
    }
    const DlvMap& map = parsed.value();

    REQUIRE(map.monsters.size() == 1);
    CHECK(map.monsters[0].name == "Lord Tantalus");
    CHECK(map.monsters[0].raw[100] == std::byte{7});
    CHECK(map.monsters[0].hitPoints == 120);
    CHECK(map.monsters[0].kind == 96);
    CHECK(map.monsters[0].hostility == 4);
    CHECK(map.monsters[0].aiState == 5);
    CHECK(map.monsters[0].carried == 481);
    CHECK(map.monsters[0].radius == 40);
    CHECK(map.monsters[0].height == 180);
    CHECK(map.monsters[0].position == std::array<std::int16_t, 3>{-1400, 1488, -24});
    CHECK(map.monsters[0].yaw == 512);
    CHECK(map.monsters[0].sector == 9);
    CHECK(map.monsters[0].startPosition[2] == -20);
    REQUIRE(map.objects.size() == 1);
    CHECK(map.objects[0].raw[99] == std::byte{9});
    CHECK(map.objects[0].kind == 70);
    CHECK(map.objects[0].descriptor == 49);
    CHECK(map.objects[0].position == std::array<std::int32_t, 3>{-15488, 17024, 600});
    CHECK(map.objects[0].sector == 191);
    CHECK(map.objects[0].item == 397);
    REQUIRE(map.chests.size() == 1);
    CHECK(map.chests[0].type == 7);
    CHECK(map.chests[0].flags == 1);
    CHECK(map.chests[0].items[0] == std::byte{0x2A});
    const auto slots = mm6r::data::chestItems(map.chests[0]);
    REQUIRE(slots.size() >= 3);
    CHECK(slots[0] == 42);
    CHECK(slots[1] == 0); // empty
    CHECK(slots[2] == -1);
    CHECK(map.chests[0].inventory[5] == -3);

    REQUIRE(map.doors.size() == 2);
    const auto& lift = map.doors[0];
    CHECK(lift.id == 4);
    CHECK(lift.direction[2] == 0x10000);
    CHECK(lift.moveLength == 250);
    CHECK(lift.openSpeed == 85);
    CHECK(lift.state == 2);
    CHECK(lift.vertices == std::vector<std::uint16_t>{1, 3});
    CHECK(lift.faces == std::vector<std::uint16_t>{0});
    CHECK(lift.sectors == std::vector<std::uint16_t>{1});
    CHECK(lift.textureDeltaU == std::vector<std::int16_t>{16});
    CHECK(lift.textureDeltaV == std::vector<std::int16_t>{-16});
    CHECK(lift.xOffsets == std::vector<std::int16_t>{10, 30});
    CHECK(lift.zOffsets == std::vector<std::int16_t>{12, 32});
    CHECK(map.doors[1].vertices.empty());
    CHECK(map.eventVariables[0] == std::byte{1});
    CHECK(map.time[55] == std::byte{2});
}

TEST_CASE("parseDlv rejects data that disagrees with the map") {
    const auto state = sampleState();
    const auto bytes = mm6r::test::writeDlv(state);
    const auto size = mm6r::test::dlvDoorDataSize(state.doors);

    CHECK_FALSE(parseDlv(bytes, geometry(size + 2), "test.dlv").ok());
    auto truncated = bytes;
    truncated.pop_back();
    CHECK_FALSE(parseDlv(truncated, geometry(size), "test.dlv").ok());
    auto trailing = bytes;
    trailing.push_back(std::byte{0});
    CHECK_FALSE(parseDlv(trailing, geometry(size), "test.dlv").ok());

    auto badVertex = state;
    badVertex.doors[0].vertices[1] = 4;
    CHECK_FALSE(parseDlv(mm6r::test::writeDlv(badVertex), geometry(size), "test.dlv").ok());
    auto badFace = state;
    badFace.doors[0].faces[0] = 2;
    CHECK_FALSE(parseDlv(mm6r::test::writeDlv(badFace), geometry(size), "test.dlv").ok());
    auto badSector = state;
    badSector.doors[0].sectors[0] = 2;
    CHECK_FALSE(parseDlv(mm6r::test::writeDlv(badSector), geometry(size), "test.dlv").ok());
}

TEST_CASE("a map's fog is kept after its sky, as the exe keeps it") {
    std::array<std::byte, 56> time{};
    mm6r::data::putMapSky(time, "sky07");
    mm6r::data::putMapFog(time, {.flags = 1, .start = 4096, .end = 8192});
    CHECK(mm6r::data::mapSky(time) == "sky07");
    const auto fog = mm6r::data::mapFog(time);
    CHECK(fog.on());
    CHECK(fog.start == 4096);
    CHECK(fog.end == 8192);
    CHECK(time[0x14] == std::byte{1});
    CHECK(time[0x19] == std::byte{0x10}); // 4096, little-endian at 0x18
    CHECK(time[0x1d] == std::byte{0x20}); // 8192 at 0x1c
    CHECK_FALSE(mm6r::data::mapFog(std::array<std::byte, 56>{}).on());
}
