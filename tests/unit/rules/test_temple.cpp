#include "mm6r/rules/temple.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <filesystem>
#include <ostream>
#include <utility>

using mm6r::rules::Character;
using mm6r::rules::TempleRules;

namespace {

constexpr std::int64_t kDay = std::int64_t{256} * 60 * 24; // ticks
constexpr std::size_t kAfraid = 3;
constexpr std::size_t kUnconscious = 13;
constexpr std::size_t kDead = 14;
constexpr std::size_t kEradicated = 16;

TempleRules mm6Temples() {
    auto rules = mm6r::rules::loadTempleRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

Character hurt() {
    Character character;
    character.hitPoints = 10;
    character.spellPoints = 5;
    return character;
}

} // namespace

TEST_CASE("temple: healing costs by the worst condition and the day it began, read from the exe") {
    const auto rules = mm6Temples();
    auto c = hurt();
    // Nothing worse than hurt: the day of an unset condition, 1, × 1 × the multiplier.
    CHECK(healPrice(rules, c, 10.0) == 10);
    // Afraid since a day of the week 3 (ticks of day 2): 3 × 1.
    c.conditions[kAfraid] = (2 * kDay) + 5;
    CHECK(healPrice(rules, c, 10.0) == 30);
    // Dead since day 8 (the week's first again): 1 × 5.
    c.conditions[kDead] = 7 * kDay;
    CHECK(healPrice(rules, c, 10.0) == 50);
    // Eradicated since day 5: 5 × 10.
    c.conditions[kEradicated] = 4 * kDay;
    CHECK(healPrice(rules, c, 10.0) == 500);
    CHECK(healPrice(rules, hurt(), 0.2) == 1); // at least 1
}

TEST_CASE("temple: what each temple heals and offers, read from the exe") {
    const auto rules = mm6Temples();
    const auto full = [](const mm6r::rules::Character&) { return std::pair{30, 10}; };
    // New Sorpigal's (69) heals the eradicated not: it offers nothing while so.
    auto eradicated = hurt();
    eradicated.conditions[kAfraid] = 1;
    eradicated.conditions[kEradicated] = 1;
    CHECK_FALSE(offersHealing(rules, 69, eradicated, 30, 10));
    // Temple Stone (70) heals everything.
    CHECK(offersHealing(rules, 70, eradicated, 30, 10));
    auto healed = eradicated;
    heal(rules, 70, healed, full);
    CHECK(mm6r::rules::worstCondition(healed) == mm6r::rules::kConditions);
    CHECK(healed.hitPoints == 30);
    // At once: HP and SP as full as they are once the conditions are gone
    // (the afraid have fewer here).
    auto afraid = hurt();
    afraid.conditions[kAfraid] = 1;
    heal(rules, 70, afraid, [](const mm6r::rules::Character& c) {
        return c.conditions[kAfraid] != 0 ? std::pair{20, 5} : std::pair{30, 10};
    });
    CHECK(afraid.hitPoints == 30);
    CHECK(afraid.spellPoints == 10);
    // Nothing to heal: nothing offered.
    auto well = hurt();
    well.hitPoints = 30;
    well.spellPoints = 10;
    CHECK_FALSE(offersHealing(rules, 69, well, 30, 10));
    CHECK(offersHealing(rules, 69, hurt(), 30, 10));
    // Temple Baa (78) keeps death and worse but heals what is below them,
    // HP and SP left as they are.
    auto dead = hurt();
    dead.conditions[kAfraid] = 1;
    dead.conditions[kDead] = 1;
    CHECK(offersHealing(rules, 78, dead, 30, 10));
    heal(rules, 78, dead, full);
    CHECK(dead.conditions[kAfraid] == 0);
    CHECK(dead.conditions[kDead] == 1);
    CHECK(dead.hitPoints == 10);
    // Unconscious under death counts not.
    auto gone = hurt();
    gone.conditions[kUnconscious] = 1;
    gone.conditions[kDead] = 1;
    CHECK_FALSE(offersHealing(rules, 78, gone, 30, 10));
}

TEST_CASE("temple: a donation costs the multiplier and raises the reputation to 200, read from the exe") {
    const auto rules = mm6Temples();
    CHECK(mm6r::rules::donationPrice(10.0) == 10);
    CHECK(donatedReputation(rules, 69, 0) == 200);
    CHECK(donatedReputation(rules, 69, 150) == 200);
    CHECK(donatedReputation(rules, 69, 300) == 300);
    CHECK(donatedReputation(rules, 69, -1000) == -800);
    // Temple Baa lowers it instead, while above -800.
    CHECK(donatedReputation(rules, 78, 0) == 0);        // 200, then 200 less
    CHECK(donatedReputation(rules, 78, -1000) == -800); // 200 more, then not above -800
    CHECK_FALSE(mm6r::rules::parseTempleRules(R"({"temples": {"severities": 1}})", "a.json").ok());
}
