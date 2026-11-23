#include "mm6r/rules/journeys.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <numbers>
#include <ostream>

using mm6r::rules::loadJourneys;
using mm6r::rules::parseJourneys;

TEST_CASE("parseJourneys reads the journeys of stables and boats") {
    const auto journeys = parseJourneys(
        R"({"journeys": [
            {"house": 48, "map": "OutD3.odm", "weekdays": [1, 3, 5], "days": 2, "position": [100, -200, 30],
             "yawDegrees": 180, "questBit": 0},
            {"house": 49, "map": "oute3.odm", "weekdays": [0], "days": 4, "position": [0, 0, 0],
             "yawDegrees": 90, "questBit": 178}]})",
        "test.json");
    REQUIRE(journeys.ok());
    REQUIRE(journeys.value().list.size() == 2);
    const auto from48 = journeys.value().from(48);
    REQUIRE(from48.size() == 1);
    const auto& coach = *from48[0];
    CHECK(coach.map == "outd3.odm");
    CHECK(coach.days == 2);
    CHECK(coach.position.x == doctest::Approx(100.0f));
    CHECK(coach.position.y == doctest::Approx(-200.0f));
    CHECK(coach.position.z == doctest::Approx(30.0f));
    CHECK(coach.yaw == doctest::Approx(std::numbers::pi_v<float>));
    CHECK(coach.questBit == 0);
    // Monday, Wednesday and Friday (0 Sunday).
    CHECK(coach.runsOn(1));
    CHECK_FALSE(coach.runsOn(2));
    CHECK(coach.runsOn(5));
    CHECK_FALSE(coach.runsOn(0));
    CHECK(journeys.value().from(49)[0]->questBit == 178);
    CHECK(journeys.value().from(49)[0]->runsOn(0));
    CHECK(journeys.value().from(50).empty());
}

TEST_CASE("parseJourneys takes a file without journeys to have none") {
    const auto journeys = parseJourneys(R"({"travel": {}})", "test.json");
    REQUIRE(journeys.ok());
    CHECK(journeys.value().list.empty());
}

TEST_CASE("parseJourneys names what is wrong") {
    const auto contextOf = [](const char* json) { return parseJourneys(json, "a.json").error().context; };
    CHECK(parseJourneys("{", "a.json").error().context == "a.json");
    CHECK(contextOf(R"({"journeys": {}})") == "a.json: journeys");
    CHECK(contextOf(R"({"journeys": [{"map": "a.blv", "weekdays": [], "days": 1, "position": [0, 0, 0],
                        "yawDegrees": 0, "questBit": 0}]})") == "a.json: journeys[0].house");
    CHECK(
        contextOf(R"({"journeys": [{"house": 1, "map": "x", "weekdays": [], "days": 1, "position": [0, 0, 0],
                        "yawDegrees": 0, "questBit": 0}]})") == "a.json: journeys[0].map");
    CHECK(contextOf(R"({"journeys": [{"house": 1, "map": "a.blv", "weekdays": [7], "days": 1,
                        "position": [0, 0, 0], "yawDegrees": 0, "questBit": 0}]})") ==
          "a.json: journeys[0].weekdays");
    CHECK(contextOf(R"({"journeys": [{"house": 1, "map": "a.blv", "weekdays": [], "days": 0,
                        "position": [0, 0, 0], "yawDegrees": 0, "questBit": 0}]})") ==
          "a.json: journeys[0].days");
    CHECK(
        contextOf(R"({"journeys": [{"house": 1, "map": "a.blv", "weekdays": [], "days": 1, "position": [0, 0],
                        "yawDegrees": 0, "questBit": 0}]})") == "a.json: journeys[0].position");
    CHECK(contextOf(R"({"journeys": [{"house": 1, "map": "a.blv", "weekdays": [], "days": 1,
                        "position": [0, 0, 0], "questBit": 0}]})") == "a.json: journeys[0].yawDegrees");
    CHECK(contextOf(R"({"journeys": [{"house": 1, "map": "a.blv", "weekdays": [], "days": 1,
                        "position": [0, 0, 0], "yawDegrees": 0}]})") == "a.json: journeys[0].questBit");
    CHECK_FALSE(loadJourneys("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json has the journeys of every stable and boat") {
    const auto journeys = loadJourneys(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(journeys.ok());
    CHECK(journeys.value().list.size() == 36);
    // The coach of New Sorpigal to Castle Ironfist, as read in the original.
    const auto coach = journeys.value().from(48);
    REQUIRE(coach.size() == 1);
    CHECK(coach[0]->map == "outd3.odm");
    CHECK(coach[0]->days == 2);
    CHECK(coach[0]->position.x == doctest::Approx(14317.0f));
    CHECK(coach[0]->position.y == doctest::Approx(2696.0f));
    for (std::uint32_t house = 48; house <= 67; ++house) {
        CHECK_MESSAGE(!journeys.value().from(house).empty(), house);
    }
}
