#include "mm6r/rules/saves.h"

#include <doctest/doctest.h>

#include <ostream>

using mm6r::rules::parseSaveRules;

TEST_CASE("parseSaveRules reads the places, the texts and where the game is not saved") {
    const auto rules = parseSaveRules(
        R"({"saves": {"slots": 5, "autosaveText": 1, "emptyText": 2, "never": "a.blv", "neverText": 3,
                      "firstSky": "b"}})",
        "t.json");
    REQUIRE(rules.ok());
    CHECK(rules.value().slots == 5);
    CHECK(rules.value().autosaveText == 1);
    CHECK(rules.value().emptyText == 2);
    CHECK(rules.value().never == "a.blv");
    CHECK(rules.value().neverText == 3);
    CHECK(rules.value().firstSky == "b");
}

TEST_CASE("parseSaveRules names what is wrong") {
    CHECK(parseSaveRules("[", "a.json").error().context == "a.json");
    CHECK(parseSaveRules("{}", "b.json").error().context == "b.json: saves");
    CHECK(parseSaveRules(R"({"saves": {"slots": -1}})", "c.json").error().context == "c.json: saves.slots");
    CHECK(parseSaveRules(R"({"saves": {"slots": 5, "autosaveText": 1, "emptyText": 2, "neverText": 3}})",
                         "d.json")
              .error()
              .context == "d.json: saves.never");
}
