#include "mm6r/rules/rest.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <random>
#include <utility>
#include <vector>

using mm6r::rules::Buff;
using mm6r::rules::Character;
using mm6r::rules::RestRules;

namespace {

constexpr std::size_t kWeak = 1;
constexpr std::size_t kAsleep = 2;
constexpr std::size_t kInsane = 5;
constexpr std::size_t kPoison1 = 6;
constexpr std::size_t kDisease2 = 9;
constexpr std::size_t kPoison3 = 10;
constexpr std::size_t kUnconscious = 13;
constexpr std::size_t kDead = 14;

RestRules mm6Rest() {
    auto rules = mm6r::rules::loadRestRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

// Full points: 100 hit, 40 spell; known after the bonuses went.
std::pair<int, int> full(const Character& character) {
    return {character.statisticBonuses.at(0) == 0 ? 100 : -1, 40};
}

} // namespace

TEST_CASE("rest: the rules read from the exe") {
    const auto rules = mm6Rest();
    CHECK(rules.hostileOutdoors == 5120);
    CHECK(rules.hostileIndoors == 2560);
    CHECK(rules.healMinutes == 480);
    CHECK(rules.dawnHour == 5);
    CHECK(rules.roomAfterDawn == 60);
    CHECK(rules.hourWait == 60);
    CHECK(rules.minutesWait == 5);
    CHECK(rules.minutesPerFrame == 6);
    CHECK(rules.framesPerSecond == 30);
    CHECK(rules.sleep == kAsleep);
}

TEST_CASE("rest: food by the ground under the party, less what hirelings take off") {
    const auto rules = mm6Rest();
    CHECK(restFood(rules, true, std::nullopt, {}) == 2);      // indoors
    CHECK(restFood(rules, false, std::nullopt, {}) == 2);     // in the air or on a building
    CHECK(restFood(rules, false, std::uint16_t{0}, {}) == 1); // grass
    CHECK(restFood(rules, false, std::uint16_t{1}, {}) == 3); // snow
    CHECK(restFood(rules, false, std::uint16_t{7}, {}) == 3); // swamp
    CHECK(restFood(rules, false, std::uint16_t{2}, {}) == 5); // sand
    CHECK(restFood(rules, false, std::uint16_t{3}, {}) == 4); // volcanic
    CHECK(restFood(rules, false, std::uint16_t{6}, {}) == 4); // cracked
    CHECK(restFood(rules, false, std::uint16_t{4}, {}) == 2); // dirt and the rest
    // Porter -1, Quarter Master -2, Gypsy -1, each once; at least 1.
    const std::array<std::uint32_t, 2> porterTwice{29, 29};
    CHECK(restFood(rules, false, std::uint16_t{2}, porterTwice) == 4);
    const std::array<std::uint32_t, 2> masterGypsy{30, 48};
    CHECK(restFood(rules, false, std::uint16_t{2}, masterGypsy) == 2);
    CHECK(restFood(rules, false, std::uint16_t{0}, masterGypsy) == 1);
}

TEST_CASE("rest: Wait until Dawn waits to 5:00, of the next day from 5:00 on") {
    const auto rules = mm6Rest();
    CHECK(minutesToDawn(rules, 0, 0) == 300);
    CHECK(minutesToDawn(rules, 4, 59) == 1);
    CHECK(minutesToDawn(rules, 5, 0) == 24 * 60);
    CHECK(minutesToDawn(rules, 5, 30) == (24 * 60) - 30);
    CHECK(minutesToDawn(rules, 22, 15) == (7 * 60) - 15);
}

TEST_CASE("rest: the heal clears the light conditions and fills the points") {
    const auto rules = mm6Rest();
    Character c;
    c.statisticBonuses.at(0) = 5; // goes before the points are counted
    c.armorClassBonus = 3;
    c.conditions.at(kWeak) = 1;
    c.conditions.at(kAsleep) = 1;
    c.conditions.at(kUnconscious) = 1;
    c.conditions.at(kInsane) = 1;
    restHeal(rules, c, full);
    CHECK(c.statisticBonuses.at(0) == 0);
    CHECK(c.armorClassBonus == 0);
    CHECK(c.conditions.at(kWeak) == 0);
    CHECK(c.conditions.at(kAsleep) == 0);
    CHECK(c.conditions.at(kUnconscious) == 0);
    CHECK(c.conditions.at(kInsane) == 1); // kept
    CHECK(c.hitPoints == 100);
    CHECK(c.spellPoints == 0); // insane: none
}

TEST_CASE("rest: poisons and diseases divide the points; the dead are not healed") {
    const auto rules = mm6Rest();
    Character poisoned;
    poisoned.conditions.at(kPoison1) = 1;
    poisoned.conditions.at(kDisease2) = 1; // the worse one counts
    restHeal(rules, poisoned, full);
    CHECK(poisoned.hitPoints == 33);
    CHECK(poisoned.spellPoints == 13);
    CHECK(poisoned.conditions.at(kPoison1) == 1);
    Character worst;
    worst.conditions.at(kPoison3) = 1;
    restHeal(rules, worst, full);
    CHECK(worst.hitPoints == 25);

    Character dead;
    dead.conditions.at(kDead) = 1;
    dead.conditions.at(kWeak) = 1;
    dead.statisticBonuses.at(0) = 5;
    restHeal(rules, dead, full);
    CHECK(dead.hitPoints == 0);
    CHECK(dead.conditions.at(kWeak) == 1);
    CHECK(dead.statisticBonuses.at(0) == 0); // the bonuses go all the same
}

TEST_CASE("rest: the heal takes every spell off the character, however long it would last, dead too") {
    const auto rules = mm6Rest();
    Character c;
    c.buffs.at(0) = Buff{.expires = 1'000'000'000, .power = 5, .mastery = 3, .caster = 1};
    c.buffs.at(15).expires = 7;
    restHeal(rules, c, full);
    CHECK(std::ranges::none_of(c.buffs, [](const Buff& buff) { return buff.active(); }));
    CHECK(c.buffs.at(0).power == 0);

    Character dead;
    dead.conditions.at(kDead) = 1;
    dead.buffs.at(3).expires = 1'000'000'000;
    restHeal(rules, dead, full);
    CHECK_FALSE(dead.buffs.at(3).active());
}

TEST_CASE("rest: days without rest weaken, eat food, then harm") {
    const auto rules = mm6Rest();
    std::array<Character, 2> party{};
    party[0].hitPoints = 30;
    party[1].hitPoints = 30;
    std::mt19937 random(1);
    std::int32_t food = 3;
    missRest(rules, party, food, 1, 77, random); // the first day: nothing
    CHECK(food == 3);
    CHECK(party[0].conditions.at(kWeak) == 0);
    missRest(rules, party, food, 2, 77, random);
    CHECK(food == 2);
    CHECK(party[0].conditions.at(kWeak) == 77);
    CHECK(party[1].conditions.at(kWeak) == 77);
    // Without food the hit points go instead: 30 / 3 + 1.
    food = 0;
    missRest(rules, party, food, 2, 99, random);
    CHECK(food == 0);
    CHECK(party[0].hitPoints == 11);
    CHECK(party[0].conditions.at(kWeak) == 77); // already weak
}
