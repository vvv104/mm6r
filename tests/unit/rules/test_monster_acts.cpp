#include "mm6r/rules/monster_acts.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using mm6r::rules::parseMonsterActs;

namespace {

std::string actsWith(const std::string& extra) {
    return R"({"monsterActs": {"stand": 256, "fidgetPercent": 50, "walkOffset": 32, "nearMost": 30,
        "nearOutdoors": 5632, "nearIndoors": 10240, "wanderRadius": [1024, 2560, 5120, 0, 10240],
        "pausePercent": 25, "pause": 128, "pauseSpread": 128, "turnSpread": 256, "walkTicks": 32,
        "bump": 256, "waterKinds": [58, 151], "shoreTurn": 32, "shoreFlee": 128)" +
           extra + "}}";
}

} // namespace

TEST_CASE("parseMonsterActs reads how monsters act and move") {
    const auto rules = parseMonsterActs(actsWith(R"(, "fastest": 1000)"), "test");
    REQUIRE(rules.ok());
    const auto& r = rules.value();
    CHECK(r.stand == 256);
    CHECK(r.fidgetPercent == 50);
    CHECK(r.walkOffset == 32);
    CHECK(r.nearMost == 30);
    CHECK(r.nearOutdoors == doctest::Approx(5632.0f));
    CHECK(r.nearIndoors == doctest::Approx(10240.0f));
    CHECK(r.wanderRadius[2] == doctest::Approx(5120.0f));
    CHECK(r.wanderRadius[3] == doctest::Approx(0.0f));
    CHECK(r.pausePercent == 25);
    CHECK(r.pause == 128);
    CHECK(r.pauseSpread == 128);
    CHECK(r.turnSpread == 256);
    CHECK(r.walkTicks == 32);
    CHECK(r.bump == 256);
    CHECK(r.fastest == doctest::Approx(1000.0f));
    CHECK(r.waterKinds == std::vector<int>{58, 151});
    CHECK(r.shoreTurn == 32);
    CHECK(r.shoreFlee == 128);

    const auto none = parseMonsterActs("{}", "test");
    REQUIRE(none.ok());
    CHECK(none.value().stand == 0);

    CHECK_FALSE(parseMonsterActs(actsWith(""), "test").ok());
    CHECK_FALSE(parseMonsterActs(actsWith(R"(, "fastest": 1000, "fidgetPercent": 101)"), "test").ok());
}
