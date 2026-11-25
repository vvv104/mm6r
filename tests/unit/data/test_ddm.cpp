#include "mm6r/data/ddm.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <ostream>
#include <vector>

#include "support/dlv_writer.h"

using mm6r::data::DdmMap;

namespace {

DdmMap sampleState() {
    DdmMap map;
    map.monsters.resize(1);
    map.monsters[0].name = "Goblin Chief";
    map.monsters[0].kind = 78;
    map.monsters[0].position = {-6000, 2000, 96};
    map.monsters[0].startPosition = map.monsters[0].position;
    map.objects.resize(2);
    map.objects[1].raw[10] = std::byte{9};
    map.chests.resize(1);
    map.chests[0].type = 3;
    map.chests[0].inventory[4] = 2;
    map.eventVariables[7] = std::byte{1};
    map.time[0] = std::byte{5};
    return map;
}

} // namespace

TEST_CASE("parseDdm reads monsters, objects, chests and variables") {
    const auto parsed = mm6r::data::parseDdm(mm6r::test::writeDdm(sampleState()), "village.ddm");
    REQUIRE(parsed.ok());
    const auto& map = parsed.value();
    REQUIRE(map.monsters.size() == 1);
    CHECK(map.monsters[0].name == "Goblin Chief");
    CHECK(map.monsters[0].kind == 78);
    CHECK(map.monsters[0].position[0] == -6000);
    REQUIRE(map.objects.size() == 2);
    CHECK(map.objects[1].raw[10] == std::byte{9});
    REQUIRE(map.chests.size() == 1);
    CHECK(map.chests[0].type == 3);
    CHECK(map.chests[0].inventory[4] == 2);
    CHECK(map.eventVariables[7] == std::byte{1});
    CHECK(map.time[0] == std::byte{5});
}

TEST_CASE("parseDdm rejects truncated data and trailing bytes") {
    auto bytes = mm6r::test::writeDdm(sampleState());
    auto truncated = bytes;
    truncated.pop_back();
    CHECK_FALSE(mm6r::data::parseDdm(truncated, "x.ddm").ok());
    bytes.push_back(std::byte{0});
    CHECK_FALSE(mm6r::data::parseDdm(bytes, "x.ddm").ok());
}

TEST_CASE("ddmExploration reads the cells seen fully and at all, rows from the north, high bit first") {
    std::array<std::byte, 1944> header{};
    header[8] = std::byte{0x80};          // full: row 0, column 0
    header[8 + 11 + 1] = std::byte{0x01}; // full: row 1 (11 bytes a row), column 15
    header[8 + 968] = std::byte{0xC0};    // partial: row 0, columns 0 and 1
    const auto seen = mm6r::data::ddmExploration(header);
    REQUIRE(seen.full.size() == 88 * 88);
    REQUIRE(seen.partial.size() == 88 * 88);
    CHECK(seen.full[0]);
    CHECK_FALSE(seen.full[1]);
    CHECK(seen.full[88 + 15]);
    CHECK(seen.partial[0]);
    CHECK(seen.partial[1]);
    CHECK_FALSE(seen.partial[2]);
    std::size_t set = 0;
    for (const bool cell : seen.full) {
        set += cell ? 1 : 0;
    }
    CHECK(set == 2);
}
