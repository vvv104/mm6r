#include "mm6r/rules/monster_acts.h"

#include <doctest/doctest.h>

#include <string>
#include <vector>

using mm6r::rules::parseMonsterActs;

namespace {

// `missiles` goes into the missiles' object.
std::string actsWith(const std::string& extra, const std::string& missiles = "") {
    return R"({"monsterActs": {"stand": 256, "fidgetPercent": 50, "walkOffset": 32, "nearMost": 30,
        "nearOutdoors": 5632, "nearIndoors": 10240, "sightIndoors": 5120, "wanderRadius": [1024, 2560, 5120, 0, 10240],
        "pausePercent": 25, "pause": 128, "pauseSpread": 128, "turnSpread": 256, "walkTicks": 32,
        "bump": 256, "fallGravity": 5120, "waterKinds": [58, 151], "shoreTurn": 32, "shoreFlee": 128,
        "hostile": 4, "anger": [0, 307.2, 1024, 2560], "meleeReach": 307.2, "closeReach": 1024,
        "attackReach": 5120, "chaseNear": 32, "chaseFar": 128, "chaseLong": 256, "chaseTurn": 256,
        "circleTurn": 16, "circleTicks": 128, "blindTicks": 64, "recoveryScale": 2.1333333,
        "faceSpread": 256, "missiles": {"first": {"ARROW": 500, "POIS": 550},
        "second": {"FIREAR": 510, "POISON": 550}, "swaps": [{"kinds": [148, 149], "from": 560, "to": 590}],
        "spellWords": {"FIRE": 4}, "spellObjects": {"4": 1030}, "attackHeight": 0.75, "spellHeight": 0.5,
        "bursts": {"590": 561}, "reach": 5120, "lostBeyond": 5020, "neverLost": [4090], )" +
           missiles + R"(
        "shatters": {"3090": {"into": 3092, "pieces": 7, "turn": 256, "turnUnits": 2048, "speed": 1000}}})" +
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
    CHECK(r.sightIndoors == doctest::Approx(5120.0f));
    CHECK(r.wanderRadius[2] == doctest::Approx(5120.0f));
    CHECK(r.wanderRadius[3] == doctest::Approx(0.0f));
    CHECK(r.pausePercent == 25);
    CHECK(r.pause == 128);
    CHECK(r.pauseSpread == 128);
    CHECK(r.turnSpread == 256);
    CHECK(r.walkTicks == 32);
    CHECK(r.bump == 256);
    CHECK(r.fastest == doctest::Approx(1000.0f));
    CHECK(r.fallGravity == doctest::Approx(5120.0f));
    CHECK(r.waterKinds == std::vector<int>{58, 151});
    CHECK(r.shoreTurn == 32);
    CHECK(r.shoreFlee == 128);
    CHECK(r.fleeWounded.empty());
    CHECK(r.hostile == 4);
    CHECK(r.anger[2] == doctest::Approx(1024.0f));
    CHECK(r.meleeReach == doctest::Approx(307.2f));
    CHECK(r.attackReach == doctest::Approx(5120.0f));
    CHECK(r.chaseLong == 256);
    CHECK(r.recoveryScale == doctest::Approx(2.1333333f));
    CHECK(r.shove == 0.0f);
    CHECK(r.missiles.first.at("POIS") == 550);
    CHECK_FALSE(r.missiles.second.contains("POIS"));
    CHECK(r.missiles.second.at("FIREAR") == 510);
    REQUIRE(r.missiles.swaps.size() == 1);
    CHECK(r.missiles.swaps[0].kinds == std::vector<int>{148, 149});
    CHECK(r.missiles.swaps[0].to == 590);
    CHECK(r.missiles.spellWords.at("FIRE") == 4);
    CHECK(r.missiles.spellObjects.at(4) == 1030);
    CHECK(r.missiles.attackHeight == doctest::Approx(0.75f));
    CHECK(r.missiles.bursts.at(590) == 561);
    REQUIRE(r.missiles.shatters.contains(3090));
    CHECK(r.missiles.shatters.at(3090).into == 3092);
    CHECK(r.missiles.shatters.at(3090).pieces == 7);
    CHECK(r.missiles.shatters.at(3090).turn == doctest::Approx(3.14159265f / 4.0f));
    CHECK(r.missiles.shatters.at(3090).speed == doctest::Approx(1000.0f));
    CHECK(r.missiles.reach == doctest::Approx(5120.0f));
    CHECK(r.missiles.lostBeyond == doctest::Approx(5020.0f));
    CHECK(r.missiles.neverLost == std::vector<std::uint16_t>{4090});
    CHECK(r.missiles.pictureReach.empty());

    const auto pictured =
        parseMonsterActs(actsWith(R"(, "fastest": 1000)", R"("pictureReach": [1050],)"), "test");
    REQUIRE(pictured.ok());
    CHECK(pictured.value().missiles.pictureReach == std::vector<std::uint16_t>{1050});
    CHECK_FALSE(parseMonsterActs(actsWith(R"(, "fastest": 1000)", R"("pictureReach": 1050,)"), "test").ok());

    const auto none = parseMonsterActs("{}", "test");
    REQUIRE(none.ok());
    CHECK(none.value().stand == 0);

    CHECK_FALSE(parseMonsterActs(actsWith(""), "test").ok());
    CHECK_FALSE(parseMonsterActs(actsWith(R"(, "fastest": 1000, "fidgetPercent": 101)"), "test").ok());
}

TEST_CASE("parseMonsterActs reads the ways monsters look for, none without them") {
    const auto none = parseMonsterActs(actsWith(R"(, "fastest": 1000)"), "test");
    REQUIRE(none.ok());
    CHECK_FALSE(none.value().ways.has_value());
    const auto rules = parseMonsterActs(
        actsWith(R"(, "fastest": 1000, "ways": {"cellIndoors": 64, "cellOutdoors": 128, "most": 6000,
            "atOnce": 50, "again": 250, "home": 260, "drop": 100})"),
        "test");
    REQUIRE(rules.ok());
    const auto& ways = rules.value().ways;
    REQUIRE(ways.has_value());
    CHECK(ways->cellIndoors == doctest::Approx(64.0f));
    CHECK(ways->cellOutdoors == doctest::Approx(128.0f));
    CHECK(ways->most == 6000);
    CHECK(ways->atOnce == 50);
    CHECK(ways->again == 250);
    CHECK(ways->home == doctest::Approx(260.0f));
    CHECK(ways->drop == doctest::Approx(100.0f));
    CHECK_FALSE(parseMonsterActs(actsWith(R"(, "fastest": 1000, "ways": {"cellIndoors": 64})"), "test").ok());
    CHECK_FALSE(
        parseMonsterActs(actsWith(R"(, "fastest": 1000, "ways": {"cellIndoors": 0, "cellOutdoors": 128,
        "most": 6000, "atOnce": 50, "again": 250, "home": 260, "drop": 100})"),
                         "test")
            .ok());
}

TEST_CASE("parseMonsterActs reads who sees a monster hurt or slain and what it costs the reputation") {
    const auto none = parseMonsterActs(actsWith(R"(, "fastest": 1000)"), "test");
    REQUIRE(none.ok());
    CHECK_FALSE(none.value().witnesses.has_value());
    const auto rules = parseMonsterActs(
        actsWith(R"(, "fastest": 1000, "witnesses": {"reach": 4096, "family": 3, "oneFamily": [40, 41, 44],
            "hurt": 50, "slain": 100})"),
        "test");
    REQUIRE(rules.ok());
    const auto& seen = rules.value().witnesses;
    REQUIRE(seen.has_value());
    CHECK(seen->reach == doctest::Approx(4096.0f));
    CHECK(seen->family == 3);
    CHECK(seen->oneFamily == std::vector<int>{40, 41, 44});
    CHECK(seen->hurt == 50);
    CHECK(seen->slain == 100);
    CHECK_FALSE(
        parseMonsterActs(actsWith(R"(, "fastest": 1000, "witnesses": {"reach": 4096})"), "test").ok());
    CHECK_FALSE(parseMonsterActs(actsWith(R"(, "fastest": 1000, "witnesses": {"reach": 4096, "family": 0,
        "oneFamily": [], "hurt": 50, "slain": 100})"),
                                 "test")
                    .ok());
}
