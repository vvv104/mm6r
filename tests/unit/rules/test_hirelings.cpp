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
    const std::array<std::uint32_t, 2> two{32, 45};
    CHECK(mm6r::rules::foundGold(rules.value(), two, 100) == 130);
    const std::array<std::uint32_t, 1> other{3};
    CHECK(mm6r::rules::foundGold(rules.value(), other, 100) == 100);
}
