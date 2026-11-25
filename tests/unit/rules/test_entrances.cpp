#include "mm6r/rules/entrances.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <ostream>

using mm6r::rules::loadEntrances;
using mm6r::rules::parseEntrances;

TEST_CASE("parseEntrances reads the pictures of entrances and of the way out") {
    const auto entrances =
        parseEntrances(R"({"entrances": {"icons": {"Dungeon": "Castle"}, "exit": "ISTAIRUP"}})", "test.json");
    REQUIRE(entrances.ok());
    CHECK(entrances.value().iconOf("Dungeon") == "Castle");
    CHECK(entrances.value().iconOf("Throne") == "Throne"); // not measured: the name itself
    CHECK(entrances.value().exit == "ISTAIRUP");
    CHECK(parseEntrances("{}", "none.json").value().icons.empty());
}

TEST_CASE("parseEntrances names what is wrong") {
    CHECK(parseEntrances("{", "a.json").error().context == "a.json");
    CHECK(parseEntrances(R"({"entrances": 1})", "b.json").error().context == "b.json: entrances");
    CHECK(parseEntrances(R"({"entrances": {"icons": {"Dungeon": 1}}})", "c.json").error().context ==
          "c.json: entrances.icons.Dungeon");
    CHECK(parseEntrances(R"({"entrances": {"exit": 2}})", "d.json").error().context ==
          "d.json: entrances.exit");
    CHECK_FALSE(loadEntrances("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json has the pictures measured at the Abandoned Temple") {
    const auto entrances = loadEntrances(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(entrances.ok());
    CHECK(entrances.value().iconOf("Dungeon") == "Castle");
    CHECK(entrances.value().exit == "ISTAIRUP");
}
