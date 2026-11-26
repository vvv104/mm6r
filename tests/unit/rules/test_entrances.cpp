#include "mm6r/rules/entrances.h"
#include "mm6r/rules/item_generation.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <ostream>

using mm6r::rules::loadEntrances;
using mm6r::rules::parseEntrances;

TEST_CASE("parseEntrances reads the pictures of the panels by the dialog a move names") {
    const auto entrances =
        parseEntrances(R"({"entrances": {"pictures": {"1": "Castle", "6": "ISTAIRUP"}}})", "test.json");
    REQUIRE(entrances.ok());
    CHECK(entrances.value().pictureOf(1) == "Castle");
    CHECK(entrances.value().pictureOf(6) == "ISTAIRUP");
    CHECK(entrances.value().pictureOf(3).empty()); // not measured: none
    CHECK(parseEntrances("{}", "none.json").value().pictures.empty());
}

TEST_CASE("parseEntrances names what is wrong") {
    CHECK(parseEntrances("{", "a.json").error().context == "a.json");
    CHECK(parseEntrances(R"({"entrances": 1})", "b.json").error().context == "b.json: entrances");
    CHECK(parseEntrances(R"({"entrances": {"pictures": 1}})", "c.json").error().context ==
          "c.json: entrances.pictures");
    CHECK(parseEntrances(R"({"entrances": {"pictures": {"1": 2}}})", "d.json").error().context ==
          "d.json: entrances.pictures.1");
    CHECK(parseEntrances(R"({"entrances": {"pictures": {"x": "Castle"}}})", "e.json").error().context ==
          "e.json: entrances.pictures.x");
    CHECK(parseEntrances(R"({"entrances": {"pictures": {"256": "Castle"}}})", "f.json").error().context ==
          "f.json: entrances.pictures.256");
    CHECK_FALSE(loadEntrances("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json has the artifacts read from the exe") {
    const auto artifacts = mm6r::rules::loadArtifacts(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(artifacts.ok());
    CHECK(artifacts.value().level == 6);
    CHECK(artifacts.value().count == 30);
    CHECK_FALSE(mm6r::rules::parseArtifacts(R"({"artifacts": {"level": 6}})", "a.json").ok());
}

TEST_CASE("rules/mm6.json has the pictures measured at the Abandoned Temple and Goblinwatch") {
    const auto entrances = loadEntrances(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(entrances.ok());
    CHECK(entrances.value().pictureOf(1) == "Castle");
    CHECK(entrances.value().pictureOf(5) == "ISTAIRDN");
    CHECK(entrances.value().pictureOf(6) == "ISTAIRUP");
    CHECK(entrances.value().pictureOf(8) == "Outside");
    // The rest of the exe's table, and its two caves entered without an entrance.
    CHECK(entrances.value().pictureOf(2) == "Dungeon");
    CHECK(entrances.value().pictureOf(7) == "ITRAP");
    CHECK(entrances.value().enteredWithout.at("zddb01.blv") == 1);
}
