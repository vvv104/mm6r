#include "mm6r/rules/arrivals.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <numbers>
#include <ostream>

using mm6r::rules::loadArrivals;
using mm6r::rules::parseArrivals;

TEST_CASE("parseArrivals reads where journeys put the party") {
    const auto arrivals = parseArrivals(
        R"({"arrivals": [{"house": 48, "map": "OutD3.odm", "position": [100, -200, 30], "yawDegrees": 180}]})",
        "test.json");
    REQUIRE(arrivals.ok());
    REQUIRE(arrivals.value().list.size() == 1);
    const auto* arrival = arrivals.value().find(48, "outd3.ODM");
    REQUIRE(arrival != nullptr);
    CHECK(arrival->map == "outd3.odm");
    CHECK(arrival->position.x == doctest::Approx(100.0f));
    CHECK(arrival->position.y == doctest::Approx(-200.0f));
    CHECK(arrival->position.z == doctest::Approx(30.0f));
    CHECK(arrival->yaw == doctest::Approx(std::numbers::pi_v<float>));
    CHECK(arrivals.value().find(49, "outd3.odm") == nullptr);
    CHECK(arrivals.value().find(48, "oute3.odm") == nullptr);
}

TEST_CASE("parseArrivals takes a file without arrivals to have none") {
    const auto arrivals = parseArrivals(R"({"travel": {}})", "test.json");
    REQUIRE(arrivals.ok());
    CHECK(arrivals.value().list.empty());
}

TEST_CASE("parseArrivals names what is wrong") {
    CHECK(parseArrivals("{", "a.json").error().context == "a.json");
    CHECK(parseArrivals(R"({"arrivals": {}})", "b.json").error().context == "b.json: arrivals");
    CHECK(parseArrivals(R"({"arrivals": [{"map": "outd3.odm", "position": [0, 0, 0], "yawDegrees": 0}]})",
                        "c.json")
              .error()
              .context == "c.json: arrivals[0].house");
    CHECK(parseArrivals(R"({"arrivals": [{"house": 1, "map": "x", "position": [0, 0, 0], "yawDegrees": 0}]})",
                        "d.json")
              .error()
              .context == "d.json: arrivals[0].map");
    CHECK(
        parseArrivals(R"({"arrivals": [{"house": 1, "map": "a.blv", "position": [0, 0], "yawDegrees": 0}]})",
                      "e.json")
            .error()
            .context == "e.json: arrivals[0].position");
    CHECK(parseArrivals(R"({"arrivals": [{"house": 1, "map": "a.blv", "position": [0, 0, 0]}]})", "f.json")
              .error()
              .context == "f.json: arrivals[0].yawDegrees");
    CHECK_FALSE(loadArrivals("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json has where the coach of New Sorpigal arrives in Castle Ironfist") {
    const auto arrivals = loadArrivals(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(arrivals.ok());
    CHECK(arrivals.value().find(48, "outd3.odm") != nullptr);
}
