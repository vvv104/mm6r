#include "mm6r/rules/monster_card.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

TEST_CASE("monsterCard: the exe's lift by family, the item that shows hit points and how it moves") {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto rules = mm6r::rules::parseMonsterCard(text, "mm6.json");
    REQUIRE(rules.ok());
    const auto& card = rules.value();
    CHECK(card.kindsPerFamily == 3);
    // One lift for each family of the 173 kinds of dmonlist.bin.
    CHECK(card.familyLift.size() == 58);
    CHECK(card.liftOf(1) == card.liftOf(3));
    CHECK(card.liftOf(1) == card.familyLift[0]);
    CHECK(card.liftOf(4) == card.familyLift[1]);
    CHECK(card.liftOf(0) == 0);
    CHECK(card.liftOf(1000) == 0);
    CHECK(card.hitPointsItem > 0);
    CHECK(card.attackPercent > 0);
    CHECK(card.attackPercent < 100);
}

TEST_CASE("monsterCard: none gives the defaults; a wrong one is an error") {
    const auto none = mm6r::rules::parseMonsterCard("{}", "x.json");
    REQUIRE(none.ok());
    CHECK(none.value().familyLift.empty());
    CHECK(none.value().liftOf(5) == 0);
    CHECK_FALSE(mm6r::rules::parseMonsterCard(R"({"monsterCard": []})", "x.json").ok());
    CHECK_FALSE(mm6r::rules::parseMonsterCard(
                    R"({"monsterCard": {"kindsPerFamily": 0, "firstFidget": 1, "firstFidgetSpread": 1,
                        "stand": 1, "standSpread": 1, "attackPercent": 1, "hitPointsItem": 1,
                        "familyLift": []}})",
                    "x.json")
                    .ok());
}
