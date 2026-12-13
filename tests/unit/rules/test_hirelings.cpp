#include "mm6r/rules/hirelings.h"

#include <doctest/doctest.h>

#include <array>
#include <filesystem>
#include <ostream>

using mm6r::rules::HirelingRules;

namespace {

HirelingRules mm6Hirelings() {
    auto rules = mm6r::rules::loadHirelingRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

} // namespace

TEST_CASE("hirePrice: the join cost, but nothing for a Burglar, read from the exe") {
    const auto rules = mm6Hirelings();
    CHECK(mm6r::rules::hirePrice(rules, 1, 200) == 200);
    CHECK(mm6r::rules::hirePrice(rules, 51, 1000) == 0);
}

TEST_CASE("goldPercent and goldShare: a percent of the join cost of each, read from the exe") {
    const auto rules = mm6Hirelings();
    CHECK(mm6r::rules::goldPercent(rules, 200) == 2);
    CHECK(mm6r::rules::goldPercent(rules, 50) == 1); // at least 1
    const std::array<int, 2> costs{200, 300};
    CHECK(mm6r::rules::goldShare(rules, costs, 1000) == 50);
    CHECK(mm6r::rules::goldShare(rules, costs, 10) == 1); // at least 1
    CHECK(mm6r::rules::goldShare(rules, {}, 1000) == 0);
}

TEST_CASE("hirelingWords fills the name and the percent") {
    CHECK(mm6r::rules::hirelingWords("%01 takes %17 percent of all gold you find.", "Erin", 2) ==
          "Erin takes 2 percent of all gold you find.");
}

TEST_CASE("parseHirelingRules names what is wrong") {
    const auto bad = mm6r::rules::parseHirelingRules(R"({"hirelings": {"freeProfessions": [51]}})", "a.json");
    REQUIRE_FALSE(bad.ok());
    CHECK(bad.error().context == "a.json: hirelings.sharePerCost");
}

TEST_CASE("hirelings: some professions find more gold, read from the exe") {
    const auto rules = mm6r::rules::loadHirelingRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    // One after the other, each on what the last made (read from the exe).
    const std::array<std::uint32_t, 2> two{45, 32};
    CHECK(mm6r::rules::foundGold(rules.value(), two, 100) == 132);
    const std::array<std::uint32_t, 1> other{3};
    CHECK(mm6r::rules::foundGold(rules.value(), other, 100) == 100);
}

TEST_CASE("hirelings: what healers and cooks do, read from the exe") {
    const auto rules = mm6r::rules::loadHirelingRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    const auto& actions = rules.value().actions;
    const auto full = [](const mm6r::rules::Character&) { return 40; };
    const auto hurt = [] {
        std::array<mm6r::rules::Character, 1> party{};
        party[0].hitPoints = 3;
        party[0].conditions[6] = 5;  // poisoned
        party[0].conditions[14] = 5; // dead
        return party;
    };
    std::int32_t food = 5;
    auto party = hurt();
    REQUIRE(mm6r::rules::act(rules.value(), actions.at(10), party, food, full)); // a Healer
    CHECK(party[0].hitPoints == 40);
    CHECK(party[0].conditions[6] == 5);
    party = hurt();
    REQUIRE(mm6r::rules::act(rules.value(), actions.at(11), party, food, full)); // an Expert Healer
    CHECK(party[0].conditions[6] == 0);
    CHECK(party[0].conditions[14] == 5);
    party = hurt();
    REQUIRE(mm6r::rules::act(rules.value(), actions.at(12), party, food, full)); // a Master Healer
    CHECK(party[0].conditions[14] == 0);
    CHECK(food == 5);
    REQUIRE(mm6r::rules::act(rules.value(), actions.at(33), party, food, full)); // a Cook
    CHECK(food == 6);
    food = 13;
    REQUIRE(mm6r::rules::act(rules.value(), actions.at(34), party, food, full)); // a Chef
    CHECK(food == 14);
    CHECK_FALSE(mm6r::rules::act(rules.value(), actions.at(34), party, food, full));
    CHECK(food == 14);
}

TEST_CASE("hirelings: the spells some cast once a day, read from the exe") {
    const auto rules = mm6Hirelings();
    const auto spellOf = [&rules](std::uint32_t profession) {
        return rules.actions.at(profession).spell.value();
    };
    CHECK(spellOf(39).number == 21); // a Wind Master: Fly for two hours
    CHECK(spellOf(39).minutes == 120);
    CHECK(spellOf(40).number == 27); // a Water Master: Water Walk for three
    CHECK(spellOf(40).minutes == 180);
    CHECK(spellOf(41).number == 31); // a Gate Master: Town Portal
    CHECK(spellOf(42).number == 46); // an Acolyte: Bless
    CHECK(spellOf(42).power == 5);
    CHECK(spellOf(43).number == 51); // a Piper: Heroism
    CHECK_FALSE(rules.actions.at(10).spell.has_value());
}

TEST_CASE("hirelings: journeys take fewer days with some, read from the exe") {
    const auto rules = mm6r::rules::loadHirelingRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    using mm6r::rules::JourneyKind;
    const std::array<std::uint32_t, 2> guideAndExplorer{5, 44};
    CHECK(mm6r::rules::journeyDays(rules.value(), JourneyKind::Walk, 5, guideAndExplorer) == 3);
    const std::array<std::uint32_t, 2> pathfinderAndTracker{7, 6};
    CHECK(mm6r::rules::journeyDays(rules.value(), JourneyKind::Walk, 5, pathfinderAndTracker) == 1);
    const std::array<std::uint32_t, 1> horseman{35};
    CHECK(mm6r::rules::journeyDays(rules.value(), JourneyKind::Stable, 4, horseman) == 2);
    CHECK(mm6r::rules::journeyDays(rules.value(), JourneyKind::Boat, 4, horseman) == 4);
    const std::array<std::uint32_t, 2> sailors{8, 45};
    CHECK(mm6r::rules::journeyDays(rules.value(), JourneyKind::Boat, 6, sailors) == 2);
    CHECK(mm6r::rules::journeyKindOf(rules.value(), 56) == JourneyKind::Stable);
    CHECK(mm6r::rules::journeyKindOf(rules.value(), 57) == JourneyKind::Boat);
}

TEST_CASE("hirelings: what some professions add to every character, read from the exe") {
    const auto rules = mm6r::rules::loadHirelingRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    const std::array<std::uint32_t, 2> squireAndFool{46, 27};
    const auto bonuses = mm6r::rules::partyBonuses(rules.value(), squireAndFool);
    CHECK(bonuses.weaponSkills == 2);
    CHECK(bonuses.armorSkills == 2);
    CHECK(bonuses.luck == 5);
    CHECK(bonuses.elementResistances == 0);
    const std::array<std::uint32_t, 2> masters{16, 37};
    const auto more = mm6r::rules::partyBonuses(rules.value(), masters);
    CHECK(more.weaponSkills == 3);
    CHECK(more.armorSkills == 0);
    CHECK(more.elementResistances == 20);
    const std::array<std::uint32_t, 2> scoutAndPsychic{22, 47};
    const auto sharp = mm6r::rules::partyBonuses(rules.value(), scoutAndPsychic);
    CHECK(sharp.perception == 11);
    CHECK(sharp.luck == 10);
    const std::array<std::uint32_t, 3> learned{4, 13, 14};
    CHECK(mm6r::rules::partyBonuses(rules.value(), learned).experience == 30);
}
