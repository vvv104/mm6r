#include "mm6r/rules/potions.h"
#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <ostream>

using mm6r::rules::Character;
using mm6r::rules::PotionRules;
using mm6r::rules::Statistic;

namespace {

constexpr std::size_t kCursed = 0;
constexpr std::size_t kPoison1 = 6;
constexpr std::size_t kPoison3 = 10;
constexpr std::size_t kUnconscious = 13;
constexpr std::size_t kDead = 14;
constexpr std::int64_t kNow = 1000;
constexpr std::int64_t kMinute = 256;

const mm6r::rules::Ruleset& ruleset() {
    static const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    return rules.value();
}

const PotionRules& potions() {
    return ruleset().potions;
}

// A character of 50 hit points and 30 spell points at most.
bool takes(Character& c, int item) {
    return mm6r::rules::drink(potions(), item, c, 50, 30, kNow, kMinute);
}

Character drinker() {
    Character c;
    c.statistics.fill(13);
    c.hitPoints = 45;
    c.spellPoints = 5;
    return c;
}

int statistic(const Character& c, Statistic s) {
    return c.statistics.at(static_cast<std::size_t>(s));
}

} // namespace

TEST_CASE(
    "drink: points come back up to all of them, and wake the unconscious but not the dead, as the exe") {
    auto c = drinker();
    CHECK(takes(c, 164));
    CHECK(c.hitPoints == 50);
    CHECK(takes(c, 165));
    CHECK(c.spellPoints == 15);
    CHECK(takes(c, 161));
    CHECK(c.spellPoints == 17);
    c.hitPoints = -3;
    c.conditions.at(kUnconscious) = 5;
    CHECK(takes(c, 162));
    CHECK(c.hitPoints == -1);
    CHECK(c.conditions.at(kUnconscious) != 0);
    CHECK(takes(c, 164));
    CHECK(c.hitPoints == 9);
    CHECK(c.conditions.at(kUnconscious) == 0);
    c.conditions.at(kDead) = 5;
    CHECK(takes(c, 164));
    CHECK(c.hitPoints == 9);
    CHECK_FALSE(takes(c, 163)); // an empty bottle
    CHECK_FALSE(takes(c, 1));
}

TEST_CASE("drink: the bonuses until the next rest are set, not added, as the exe") {
    auto c = drinker();
    CHECK(takes(c, 172));
    CHECK(std::ranges::all_of(c.statisticBonuses, [](int b) { return b == 20; }));
    CHECK(takes(c, 166));
    CHECK(std::ranges::all_of(c.statisticBonuses, [](int b) { return b == 10; }));
    CHECK(takes(c, 170));
    CHECK(takes(c, 170));
    CHECK(c.armorClassBonus == 20);
    CHECK(takes(c, 168));
    CHECK(std::ranges::all_of(c.resistanceBonuses, [](int b) { return b == 10; }));
    CHECK(takes(c, 178));
    CHECK(c.levelBonus == 20);
    CHECK(c.ageBonus == 1);
}

TEST_CASE("drink: cures, the poison of a herb, and the spells of potions for six hours, as the exe") {
    auto c = drinker();
    CHECK(takes(c, 160));
    CHECK(c.conditions.at(kPoison1) == kNow);
    c.conditions.at(kPoison3) = 7;
    c.conditions.at(kCursed) = 7;
    CHECK(takes(c, 169));
    CHECK(c.conditions.at(kPoison1) == 0);
    CHECK(c.conditions.at(kPoison3) == 0);
    CHECK(c.conditions.at(kCursed) == 7);
    c.conditions.at(kDead) = 7;
    CHECK(takes(c, 171));
    CHECK(c.conditions.at(kCursed) == 0);
    CHECK(c.conditions.at(kDead) == 7);

    CHECK(takes(c, 175));
    CHECK(mm6r::rules::hasted(ruleset().characters, c));
    CHECK(takes(c, 174));
    CHECK(mm6r::rules::buffPower(ruleset().characters, c, "damage") == 5);
    const auto slot = ruleset().characters.buffs.slot("damage");
    REQUIRE(slot);
    CHECK(c.buffs.at(*slot).expires == kNow + (6 * 60 * kMinute));
}

TEST_CASE("drink: the divine potions go past all the points, only from there or below, for a year") {
    auto c = drinker();
    CHECK(takes(c, 179));
    CHECK(c.hitPoints == 145);
    CHECK(c.ageBonus == 1);
    CHECK(takes(c, 179)); // more than all already: nothing, the potion gone
    CHECK(c.hitPoints == 145);
    CHECK(c.ageBonus == 1);
    CHECK(takes(c, 180));
    CHECK(c.spellPoints == 105);
    CHECK(c.ageBonus == 2);
}

TEST_CASE("drink: an essence raises for good once, lowering what its description tells") {
    auto c = drinker();
    CHECK(takes(c, 183)); // Personality
    CHECK(statistic(c, Statistic::Personality) == 28);
    CHECK(statistic(c, Statistic::Speed) == 8);
    CHECK(statistic(c, Statistic::Accuracy) == 13);
    CHECK(takes(c, 183));
    CHECK(statistic(c, Statistic::Personality) == 28);
    CHECK(statistic(c, Statistic::Speed) == 8);
    CHECK(takes(c, 187)); // Luck
    CHECK(statistic(c, Statistic::Luck) == 28);
    CHECK(statistic(c, Statistic::Accuracy) == 8);
    CHECK(takes(c, 184)); // Endurance
    CHECK(statistic(c, Statistic::Endurance) == 28);
    CHECK(statistic(c, Statistic::Might) == 12);
    CHECK(statistic(c, Statistic::Luck) == 27);

    // Rejuvenation, as often as it likes; nothing goes below 1.
    c.ageBonus = 30;
    c.statistics.fill(2);
    CHECK(takes(c, 188));
    CHECK(c.ageBonus == 0);
    CHECK(takes(c, 188));
    CHECK(std::ranges::all_of(c.statistics, [](int s) { return s == 1; }));
}

TEST_CASE("mixing: what may be poured into what, and what a mishap breaks, as the exe") {
    const auto& rules = potions();
    CHECK(mm6r::rules::mixedAs(rules, 189) == 163);
    CHECK(mm6r::rules::mixedAs(rules, 196) == 163);
    CHECK(mm6r::rules::mixedAs(rules, 188) == 188);
    CHECK(mm6r::rules::mayMix(rules, 160, 163));
    CHECK_FALSE(mm6r::rules::mayMix(rules, 163, 160));
    CHECK_FALSE(mm6r::rules::mayMix(rules, 160, 1));
    CHECK_FALSE(mm6r::rules::mayMix(rules, 200, 164));
    CHECK(rules.mishaps[0].breaks == 0);
    CHECK(rules.mishaps[3].eradicates);

    const auto carrier = [] {
        Character c;
        c.items = {{.number = 1}, {.number = 134}, {.number = 135}, {.number = 0}};
        return c;
    };
    const auto broken = [](const Character& c, std::size_t i) {
        return (c.items.at(i).flags & mm6r::rules::kBroken) != 0;
    };
    const mm6r::rules::Random last = [](std::size_t count) { return count - 1; };
    auto c = carrier();
    mm6r::rules::breakByMishap(rules, rules.mishaps[0], c, last);
    CHECK_FALSE(broken(c, 1));
    mm6r::rules::breakByMishap(rules, rules.mishaps[1], c, last);
    CHECK(broken(c, 1));
    CHECK_FALSE(broken(c, 0));
    c = carrier();
    mm6r::rules::breakByMishap(rules, rules.mishaps[3], c, last);
    CHECK(broken(c, 0));
    CHECK(broken(c, 1));
    CHECK_FALSE(broken(c, 2)); // a wand does not break
    CHECK_FALSE(broken(c, 3));
}

TEST_CASE("parsePotions names what does not read") {
    const auto& characters = ruleset().characters;
    CHECK_FALSE(mm6r::rules::parsePotions("{}", "x.json", characters).ok());
    CHECK_FALSE(mm6r::rules::parsePotions(R"({"potions": {"effects": {"1": {"condition": "hiccups"}}}})",
                                          "x.json", characters)
                    .ok());
}
