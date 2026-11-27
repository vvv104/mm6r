#include "mm6r/rules/chests.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <ostream>
#include <utility>
#include <vector>

using mm6r::rules::ChestRules;
using mm6r::rules::Find;

namespace {

ChestRules mm6Chests() {
    auto rules = mm6r::rules::loadChestRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

// Rolls that give `values` in turn.
mm6r::rules::ChestRandom rolls(std::vector<std::size_t> values) {
    return [values = std::move(values), next = std::size_t{0}](std::size_t) mutable {
        return values.at(next++);
    };
}

} // namespace

TEST_CASE("chests: the rules read from the exe") {
    const auto rules = mm6Chests();
    CHECK(rules.columns == 9);
    CHECK(rules.rows == 9);
    CHECK(rules.extraRolls == 5);
    REQUIRE(rules.gridAt.size() == 8);
    CHECK(rules.gridAt[0] == std::array<int, 2>{42, 34});
    CHECK(rules.gridAt[1] == std::array<int, 2>{18, 30});
    CHECK(findOf(rules, 0) == Find::Nothing);
    CHECK(findOf(rules, 19) == Find::Nothing);
    CHECK(findOf(rules, 20) == Find::Gold);
    CHECK(findOf(rules, 59) == Find::Gold);
    CHECK(findOf(rules, 60) == Find::Item);
    CHECK(findOf(rules, 99) == Find::Item);
    CHECK_FALSE(mm6r::rules::parseChestRules(R"({"chests": {"nothing": 20}})", "a.json").ok());
}

TEST_CASE("chests: the gold of a level, its amount where the exe keeps it") {
    const mm6r::rules::TreasureGold gold{
        .levels = {{.least = 50, .most = 100, .item = 197}, {.least = 100, .most = 200, .item = 197}}};
    std::size_t asked = 0;
    const auto pile = goldOf(gold, 2, [&asked](std::size_t count) {
        asked = count;
        return std::size_t{7};
    });
    REQUIRE(pile.has_value());
    CHECK(pile.value_or(mm6r::rules::CharacterItem{}).number == 197);
    CHECK(pile.value_or(mm6r::rules::CharacterItem{}).special == 107);
    CHECK((pile.value_or(mm6r::rules::CharacterItem{}).flags & mm6r::rules::kIdentified) != 0);
    CHECK(asked == 101);
    CHECK_FALSE(goldOf(gold, 3, rolls({0})).has_value());
    CHECK_FALSE(goldOf(gold, 0, rolls({0})).has_value());
}

TEST_CASE("chests: the order of the cells tried, as the exe makes it") {
    // k = 0 at 2; k = 1 at 2 too (it still holds 0); k = 2 at 0; k = 3 at 3.
    const auto order = mm6r::rules::cellOrder(4, rolls({2, 2, 0, 3}));
    CHECK(order == std::vector<std::size_t>{2, 0, 1, 3});
    // Always every cell once.
    auto sorted = mm6r::rules::cellOrder(81, [](std::size_t count) { return count / 2; });
    std::ranges::sort(sorted);
    for (std::size_t i = 0; i < sorted.size(); ++i) {
        CHECK(sorted[i] == i);
    }
}

TEST_CASE("chests: a wand without charges gets them") {
    const auto rules = mm6Chests();
    mm6r::rules::CharacterItem wand{.number = 135};
    chargeWand(rules, wand, rolls({4}));
    CHECK(wand.charges == 14);
    mm6r::rules::CharacterItem charged{.number = 159, .charges = 3};
    chargeWand(rules, charged, rolls({4}));
    CHECK(charged.charges == 3);
    mm6r::rules::CharacterItem sword{.number = 1};
    chargeWand(rules, sword, rolls({4}));
    CHECK(sword.charges == 0);
}
