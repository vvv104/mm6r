#include "mm6r/rules/travel.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <ostream>

using mm6r::rules::loadTravel;
using mm6r::rules::parseTravel;

TEST_CASE("parseTravel reads how the party walks between outdoor maps") {
    const auto travel =
        parseTravel(R"({"travel": {"edge": 20000, "wrap": 40000, "days": 5, "dialog": 8}})", "test.json");
    REQUIRE(travel.ok());
    CHECK(travel.value().edge == doctest::Approx(20000.0f));
    CHECK(travel.value().wrap == doctest::Approx(40000.0f));
    CHECK(travel.value().days == 5);
    CHECK(travel.value().dialog == 8);
}

TEST_CASE("parseTravel names what is wrong") {
    CHECK(parseTravel("{", "a.json").error().context == "a.json");
    CHECK(parseTravel(R"({"newGame": {}})", "b.json").error().context == "b.json: travel");
    CHECK(parseTravel(R"({"travel": {"wrap": 300}})", "c.json").error().context == "c.json: travel.edge");
    CHECK(parseTravel(R"({"travel": {"edge": 20000, "wrap": 0}})", "d.json").error().context ==
          "d.json: travel.wrap");
    CHECK(parseTravel(R"({"travel": {"edge": 200, "wrap": 100}})", "e.json").error().context ==
          "e.json: travel.wrap");
    CHECK(parseTravel(R"({"travel": {"edge": 200, "wrap": 400, "days": 0, "dialog": 8}})", "f.json")
              .error()
              .context == "f.json: travel.days");
    CHECK_FALSE(loadTravel("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json has the edge of the outdoor maps") {
    const auto travel = loadTravel(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(travel.ok());
    CHECK(travel.value().edge == doctest::Approx(22528.0f));
}
