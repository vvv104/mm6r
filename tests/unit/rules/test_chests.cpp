#include "mm6r/rules/chests.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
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

TEST_CASE("chests: a random slot's level by the map's treasure level, as the exe") {
    const auto rules = mm6Chests();
    REQUIRE(rules.levels.size() == 7);
    // A level 1 slot is 1 anywhere; level 3 in a map of level 0 is 1 or 2,
    // in one of level 6 a 3; level 7 is past the levels of items (an artifact).
    CHECK(mm6r::rules::levelOf(rules, 1, 6, rolls({0})) == 1);
    CHECK(mm6r::rules::levelOf(rules, 3, 0, rolls({0})) == 1);
    CHECK(mm6r::rules::levelOf(rules, 3, 0, rolls({1})) == 2);
    CHECK(mm6r::rules::levelOf(rules, 3, 6, rolls({0})) == 3);
    CHECK(mm6r::rules::levelOf(rules, 6, 6, rolls({0})) == 6);
    CHECK(mm6r::rules::levelOf(rules, 7, 0, rolls({0})) == 7);
    // Past the table, the slot's own level.
    CHECK(mm6r::rules::levelOf(rules, 3, 9, rolls({})) == 3);
    CHECK(mm6r::rules::levelOf(ChestRules{}, 4, 2, rolls({})) == 4);
}

TEST_CASE("chests: an artifact none of the party carries") {
    const mm6r::rules::ArtifactRules artifacts{.level = 6, .chance = 5, .first = 400, .count = 3, .most = 3};
    const std::array<std::int32_t, 3> carried{401, 7, 0};
    // Left are 400 and 402; the second picked.
    const auto item = mm6r::rules::unheldArtifact(artifacts, carried, rolls({1}));
    CHECK(item.value_or(mm6r::rules::CharacterItem{}).number == 402);
    const std::array<std::int32_t, 3> all{400, 401, 402};
    CHECK_FALSE(mm6r::rules::unheldArtifact(artifacts, all, rolls({})).has_value());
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

TEST_CASE("chests: Disarm Traps doubled by what is worn, added to by hirelings, doubled and tripled by "
          "mastery") {
    const auto rules = mm6Chests();
    REQUIRE(rules.traps.has_value());
    const auto& traps = *rules.traps;
    using mm6r::rules::Mastery;
    mm6r::rules::Character thief;
    CHECK(disarmValue(traps, {.level = 0, .mastery = Mastery::None}, thief, {}) == 0);
    CHECK(disarmValue(traps, {.level = 4, .mastery = Mastery::Basic}, thief, {}) == 4);
    CHECK(disarmValue(traps, {.level = 4, .mastery = Mastery::Expert}, thief, {}) == 8);
    CHECK(disarmValue(traps, {.level = 4, .mastery = Mastery::Master}, thief, {}) == 12);
    const std::array<std::uint32_t, 2> hired{25, 51};
    CHECK(disarmValue(traps, {.level = 0, .mastery = Mastery::None}, thief, hired) == 12);
    CHECK(disarmValue(traps, {.level = 4, .mastery = Mastery::Basic}, thief, hired) == 16);
}

TEST_CASE(
    "chests: a trap is disarmed by the value and a roll of ten beating Lock times five (read from the exe)") {
    const auto& traps = *mm6Chests().traps;
    CHECK_FALSE(disarms(traps, 0, 0, rolls({})));
    CHECK(disarms(traps, 8, 2, rolls({3})));
    CHECK_FALSE(disarms(traps, 8, 2, rolls({2})));
}

TEST_CASE(
    "chests: Perception avoids a burst by a roll of it + 20 of 21 or more, doubled and tripled by mastery") {
    const auto& traps = *mm6Chests().traps;
    using mm6r::rules::Mastery;
    CHECK_FALSE(avoidsTrap(traps, {.level = 0, .mastery = Mastery::None}, rolls({})));
    CHECK(avoidsTrap(traps, {.level = 4, .mastery = Mastery::Basic}, rolls({21})));
    CHECK_FALSE(avoidsTrap(traps, {.level = 4, .mastery = Mastery::Basic}, rolls({20})));
    std::size_t asked = 0;
    const mm6r::rules::ChestRandom counting = [&asked](std::size_t count) {
        asked = count;
        return std::size_t{0};
    };
    (void)avoidsTrap(traps, {.level = 4, .mastery = Mastery::Expert}, counting);
    CHECK(asked == 28);
    // A Scout's 6, for one without the skill too.
    (void)avoidsTrap(traps, {.level = 4, .mastery = Mastery::Expert}, counting, 6);
    CHECK(asked == 40);
    CHECK(avoidsTrap(traps, {.level = 0, .mastery = Mastery::None}, rolls({25}), 6));
}

TEST_CASE("chests: a burst hurts 5 + Trap d20, wholly within the hand, by the square beyond, none past "
          "Expert 4's reach") {
    const auto& traps = *mm6Chests().traps;
    CHECK(trapDamage(traps, 3, rolls({0, 9, 19})) == 5 + 1 + 10 + 20);
    CHECK(trapDamage(traps, 0, rolls({})) == 5);
    CHECK(trapShare(traps, 300.0f) == doctest::Approx(1.0f));
    CHECK(trapShare(traps, 1024.0f) == doctest::Approx(0.25f));
    CHECK(trapShare(traps, 1663.0f) > 0.0f);
    CHECK(trapShare(traps, 1664.0f) == doctest::Approx(0.0f));
}
