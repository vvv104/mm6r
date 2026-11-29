#include "mm6r/rules/new_game.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <ostream>

using mm6r::rules::loadNewGame;
using mm6r::rules::parseNewGame;

TEST_CASE("parseNewGame reads the party's gold and food, none if not given") {
    const auto start =
        parseNewGame(R"({"newGame": {"map": "outa1.odm", "hour": 7, "gold": 5, "food": 3}})", "t.json");
    REQUIRE(start.ok());
    CHECK(start.value().gold == 5);
    CHECK(start.value().food == 3);
    CHECK(parseNewGame(R"({"newGame": {"map": "outa1.odm", "hour": 7}})", "t.json").value().gold == 0);
    CHECK_FALSE(parseNewGame(R"({"newGame": {"map": "outa1.odm", "hour": 7, "food": -1}})", "t.json").ok());
}

TEST_CASE("parseNewGame reads where and when a new game starts") {
    const auto start = parseNewGame(R"({"newGame": {"map": "outa1.odm", "hour": 7.5}})", "test.json");
    REQUIRE(start.ok());
    CHECK(start.value().map == "outa1.odm");
    CHECK(start.value().hour == doctest::Approx(7.5f));
    CHECK(parseNewGame(R"({"newGame": {"map": "d01.blv", "hour": 0}})", "test.json").ok());
}

TEST_CASE("parseNewGame names what is wrong") {
    CHECK(parseNewGame("[", "a.json").error().context == "a.json");
    CHECK(parseNewGame(R"({"movement": {}})", "b.json").error().context == "b.json: newGame");
    CHECK(parseNewGame(R"({"newGame": {"hour": 9}})", "c.json").error().context == "c.json: newGame.map");
    CHECK(parseNewGame(R"({"newGame": {"map": "readme.txt", "hour": 9}})", "d.json").error().context ==
          "d.json: newGame.map");
    CHECK(parseNewGame(R"({"newGame": {"map": "a.odm"}})", "e.json").error().context ==
          "e.json: newGame.hour");
    CHECK(parseNewGame(R"({"newGame": {"map": "a.odm", "hour": 24}})", "f.json").error().context ==
          "f.json: newGame.hour");
    CHECK_FALSE(loadNewGame("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json says where a new game starts") {
    const auto start = loadNewGame(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(start.ok());
    CHECK_FALSE(start.value().map.empty());
}
