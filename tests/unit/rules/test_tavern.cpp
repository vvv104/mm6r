#include "mm6r/rules/tavern.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <ostream>
#include <sstream>
#include <vector>

using mm6r::rules::TavernRules;

namespace {

TavernRules mm6Tavern() {
    auto rules = mm6r::rules::loadTavernRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

mm6r::rules::TradeRules mm6Trade() {
    std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    std::stringstream text;
    text << file.rdbuf();
    auto rules = mm6r::rules::parseTradeRules(text.str(), "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

// Rolls given in turn.
mm6r::rules::Random rolls(std::vector<std::size_t> given) {
    return [given, next = std::size_t{0}](std::size_t count) mutable {
        const auto roll = next < given.size() ? given[next] : 0;
        ++next;
        return roll % count;
    };
}

} // namespace

TEST_CASE("tavern: a room costs 0.1 × the multiplier², food 0.01 × its cube, read from the exe") {
    const auto rules = mm6Tavern();
    const auto trade = mm6Trade();
    CHECK(roomPrice(rules, trade, 10.0, 0) == 10);
    CHECK(foodPrice(rules, trade, 10.0, 0) == 10);
    CHECK(roomPrice(rules, trade, 20.0, 0) == 40);
    CHECK(foodPrice(rules, trade, 20.0, 0) == 80);
    // Merchant lowers both, never below a third.
    CHECK(foodPrice(rules, trade, 20.0, 19) == 64);
    CHECK(foodPrice(rules, trade, 20.0, 90) == 26);
    // The packs fill to the multiplier in days, while below it.
    CHECK(mm6r::rules::foodDays(10.0) == 10);
    CHECK(mm6r::rules::fillsPacks(9, 10.0));
    CHECK_FALSE(mm6r::rules::fillsPacks(10, 10.0));
}

TEST_CASE("tavern: a drink, as the exe rolls it") {
    const auto rules = mm6Tavern();
    CHECK(rules.drinkCost == 1);
    // Half the time, drunk one time in three.
    CHECK(drink(rules, rolls({1, 1})).drunk);
    CHECK_FALSE(drink(rules, rolls({1, 2})).drunk);
    // Else one time in four a statistic: the fifth of seven is Speed (the order of saves), by 5 to 10.
    const auto raised = drink(rules, rolls({0, 1, 4, 3}));
    REQUIRE(raised.statistic.has_value());
    CHECK(*raised.statistic == mm6r::rules::Statistic::Speed);
    CHECK(raised.gain == 8);
    CHECK_FALSE(drink(rules, rolls({0, 2})).statistic.has_value());
    CHECK_FALSE(mm6r::rules::parseTavernRules(R"({"tavern": {"room": 1}})", "a.json").ok());
}
