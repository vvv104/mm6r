#include "mm6r/rules/travel.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <ostream>

using mm6r::rules::loadTravel;
using mm6r::rules::parseTravel;

TEST_CASE("parseTravel reads how the party walks between outdoor maps") {
    const auto travel = parseTravel(R"({"travel": {"edge": 20000, "arrivalInset": 300}})", "test.json");
    REQUIRE(travel.ok());
    CHECK(travel.value().edge == doctest::Approx(20000.0f));
    CHECK(travel.value().arrivalInset == doctest::Approx(300.0f));
}

TEST_CASE("parseTravel names what is wrong") {
    CHECK(parseTravel("{", "a.json").error().context == "a.json");
    CHECK(parseTravel(R"({"newGame": {}})", "b.json").error().context == "b.json: travel");
    CHECK(parseTravel(R"({"travel": {"arrivalInset": 300}})", "c.json").error().context ==
          "c.json: travel.edge");
    CHECK(parseTravel(R"({"travel": {"edge": 20000, "arrivalInset": 0}})", "d.json").error().context ==
          "d.json: travel.arrivalInset");
    CHECK(parseTravel(R"({"travel": {"edge": 200, "arrivalInset": 300}})", "e.json").error().context ==
          "e.json: travel.arrivalInset");
    CHECK_FALSE(loadTravel("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json has the edge of the outdoor maps") {
    const auto travel = loadTravel(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(travel.ok());
    CHECK(travel.value().edge == doctest::Approx(22528.0f));
}
