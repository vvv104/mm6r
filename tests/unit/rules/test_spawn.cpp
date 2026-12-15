#include "mm6r/rules/spawn.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <ostream>
#include <string>
#include <vector>

using mm6r::data::MapStats;
using mm6r::rules::parseSpawnRules;
using mm6r::rules::spawnNames;
using mm6r::rules::SpawnRules;

namespace {

SpawnRules rules() {
    const auto parsed = parseSpawnRules(R"({"spawn": {"fixedFrom": 4, "letters": "ABC",
        "variants": [[90, 8], [70, 20], [50, 30], [30, 40]], "ringIndoors": 64, "ringOutdoors": 128,
        "angleUnits": 2048, "floorReach": 1024, "most": 500, "itemKinds": [20, 43]}})",
                                        "test");
    REQUIRE(parsed.ok());
    return parsed.value();
}

MapStats::Map map() {
    MapStats::Map out;
    out.monsters[0] = {.percent = 50, .picture = "Imp", .difficulty = 2, .least = 2, .most = 4};
    out.monsters[1] = {.percent = 30, .picture = "Wisp", .difficulty = 5, .least = 1, .most = 1};
    out.monsters[2] = {.percent = 20, .picture = "Toad", .difficulty = 0, .least = 3, .most = 3};
    return out;
}

// Gives the rolls in turn, each taken modulo the count asked.
mm6r::rules::Random rolls(std::vector<std::size_t> values) {
    return [values = std::move(values), at = std::size_t{0}](std::size_t count) mutable {
        const std::size_t value = values.at(at++);
        return value % count;
    };
}

} // namespace

TEST_CASE("parseSpawnRules reads the spawn object") {
    const auto read = rules();
    CHECK(read.fixedFrom == 4);
    CHECK(read.letters == "ABC");
    REQUIRE(read.variants.size() == 4);
    CHECK(read.variants[1][0] == 70);
    CHECK(read.variants[1][1] == 20);
    CHECK(read.ringIndoors == 64);
    CHECK(read.ringOutdoors == 128);
    CHECK(read.angleUnits == 2048);
    CHECK(read.floorReach == 1024);
    CHECK(read.most == 500);
    CHECK(read.itemKinds == std::array{20, 43});
    CHECK_FALSE(parseSpawnRules(R"({"spawn": {"letters": 3}})", "test").ok());
    CHECK(parseSpawnRules("{}", "test").ok());
}

TEST_CASE("spawnNames makes a rolled group of the point's monster, each its own variant") {
    // A count of 2 + (1 % 3) = 3; then the variants: 69 below 70 (A), 70
    // below 90 (B), 90 (C).
    const auto names = spawnNames(rules(), map(), 1, rolls({1, 69, 70, 90}));
    CHECK(names == std::vector<std::string>{"ImpA", "ImpB", "ImpC"});
}

TEST_CASE("spawnNames makes as many as a script summons, of a group or of one variant") {
    CHECK(spawnNames(rules(), map(), 1, rolls({69, 70, 90}), 3).size() == 3);
    const auto fixed = spawnNames(rules(), map(), rules().fixedFrom, rolls({}), 5);
    REQUIRE(fixed.size() == 5);
    CHECK(std::ranges::all_of(fixed, [&](const auto& name) { return name == fixed.front(); }));
    CHECK(spawnNames(rules(), map(), rules().fixedFrom, rolls({})).size() == 1);
}

TEST_CASE("spawnNames takes the last row above the most difficulty, the name as it is at 0") {
    // Difficulty 5 is that of 4: 29 below 30 (A).
    CHECK(spawnNames(rules(), map(), 2, rolls({0, 29})) == std::vector<std::string>{"WispA"});
    CHECK(spawnNames(rules(), map(), 3, rolls({0})) == std::vector<std::string>{"Toad", "Toad", "Toad"});
}

TEST_CASE("spawnNames makes one monster of a fixed variant from index 4 on") {
    CHECK(spawnNames(rules(), map(), 4, rolls({})) == std::vector<std::string>{"ImpA"});
    CHECK(spawnNames(rules(), map(), 8, rolls({})) == std::vector<std::string>{"WispB"});
    CHECK(spawnNames(rules(), map(), 12, rolls({})) == std::vector<std::string>{"ToadC"});
    CHECK(spawnNames(rules(), map(), 13, rolls({})).empty());
    CHECK(spawnNames(rules(), map(), 0, rolls({})).empty());
}
