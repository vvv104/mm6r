#include "mm6r/rules/monster_acts.h"

#include <doctest/doctest.h>

using mm6r::rules::parseMonsterActs;

TEST_CASE("parseMonsterActs reads how monsters act away from the party") {
    const auto rules =
        parseMonsterActs(R"({"monsterActs": {"stand": 256, "fidgetPercent": 50, "walkOffset": 32}})", "test");
    REQUIRE(rules.ok());
    CHECK(rules.value().stand == 256);
    CHECK(rules.value().fidgetPercent == 50);
    CHECK(rules.value().walkOffset == 32);

    const auto none = parseMonsterActs("{}", "test");
    REQUIRE(none.ok());
    CHECK(none.value().stand == 0);

    CHECK_FALSE(parseMonsterActs(R"({"monsterActs": {"stand": 256, "fidgetPercent": 50}})", "test").ok());
    CHECK_FALSE(
        parseMonsterActs(R"({"monsterActs": {"stand": 256, "fidgetPercent": 101, "walkOffset": 32}})", "test")
            .ok());
}
