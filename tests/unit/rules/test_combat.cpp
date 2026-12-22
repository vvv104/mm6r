#include "mm6r/rules/combat.h"
#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>
#include <glm/trigonometric.hpp>

#include <cstddef>
#include <memory>
#include <vector>

using mm6r::rules::CombatRules;
using mm6r::rules::Mastery;

namespace {

CombatRules mm6Combat() {
    const auto rules = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(rules.ok());
    return rules.value().combat;
}

// A Random giving each of `values` in turn (modulo what is asked), then 0.
mm6r::rules::Random rollingEach(std::vector<std::size_t> values) {
    auto next = std::make_shared<std::size_t>(0);
    return [values = std::move(values), next](std::size_t count) {
        const std::size_t value = *next < values.size() ? values[*next] : 0;
        ++*next;
        return value % count;
    };
}

} // namespace

TEST_CASE("combat: the exe's reach, hit, resistances, recovery and experience") {
    const auto rules = mm6Combat();
    CHECK(rules.meleeReach == doctest::Approx(407.2f));
    CHECK(rules.hitBase == 15);
    CHECK(rules.hitSpread == 30);
    CHECK(rules.attackTimes == 2);
    CHECK(rules.recovery.at("dagger") == 60);
    CHECK(rules.recovery.at("plate") == 30);
    CHECK(rules.unarmed == 100);
    CHECK(rules.armorEase == std::array{100, 50, 0});
    CHECK(rules.leastRecovery == 30);
    CHECK(rules.missCondition == 0); // cursed
    CHECK(rules.weakCondition == 1); // weak
    CHECK(rules.sharerBlockers == std::vector<int>{13, 14, 15, 16});
    CHECK(rules.tripleMastery == Mastery::Master);
    CHECK(rules.learningSkill == "learning");
}

TEST_CASE("combat: the free look's help in aiming, its cones in radians (the user's design)") {
    const auto rules = mm6Combat();
    CHECK(rules.aimCone == doctest::Approx(glm::radians(4.0f)));
    CHECK(rules.aimHold == doctest::Approx(glm::radians(8.0f)));
    CHECK(rules.aimMargin == doctest::Approx(glm::radians(1.0f)));
}

TEST_CASE("hits: a blow hits when the roll reaches the armor class and 15") {
    const auto rules = mm6Combat();
    // Armor class 10, attack 5: a roll below 10 + 30 + 10 = 50, hits from 25.
    CHECK(mm6r::rules::hits(10, 5, rules, rollingEach({25})));
    CHECK_FALSE(mm6r::rules::hits(10, 5, rules, rollingEach({24})));
    CHECK(mm6r::rules::hits(10, 5, rules, rollingEach({49})));
    // Asked of 50 numbers.
    std::size_t asked = 0;
    (void)mm6r::rules::hits(10, 5, rules, [&asked](std::size_t count) {
        asked = count;
        return std::size_t{0};
    });
    CHECK(asked == 50);
    // A shot of band 2 needs 37 (25 and a half of it), of band 3 50.
    CHECK_FALSE(mm6r::rules::hits(10, 20, rules, rollingEach({36}), 0, 2));
    CHECK(mm6r::rules::hits(10, 20, rules, rollingEach({37}), 0, 2));
    CHECK_FALSE(mm6r::rules::hits(10, 20, rules, rollingEach({49}), 0, 3));
    CHECK(mm6r::rules::hits(10, 20, rules, rollingEach({50}), 0, 3));
    CHECK(mm6r::rules::hits(10, 20, rules, rollingEach({25}), 0, 200));
}

TEST_CASE("resisted halves the damage while the rolls get past the resistance, at most four times") {
    const auto rules = mm6Combat();
    // Resistance 10: rolls of 40; 30 and over halve.
    CHECK(mm6r::rules::resisted(100, 10, rules, rollingEach({0})) == 100);
    CHECK(mm6r::rules::resisted(100, 10, rules, rollingEach({30, 0})) == 50);
    CHECK(mm6r::rules::resisted(100, 10, rules, rollingEach({30, 35, 0})) == 25);
    CHECK(mm6r::rules::resisted(100, 10, rules, rollingEach({39, 39, 39, 39, 39})) == 6);
    // None: never halved; immune: nothing.
    CHECK(mm6r::rules::resisted(100, 0, rules, rollingEach({29, 29})) == 100);
    CHECK(mm6r::rules::resisted(100, std::nullopt, rules, rollingEach({})) == 0);
    CHECK(mm6r::rules::resisted(100, 200, rules, rollingEach({})) == 0);
}

TEST_CASE("spellHolds: a roll below level + resistance + 30 under 30 (read from the exe)") {
    const auto rules = mm6Combat();
    std::size_t asked = 0;
    CHECK(mm6r::rules::spellHolds(5, 10, rules, [&asked](std::size_t count) {
        asked = count;
        return std::size_t{29};
    }));
    CHECK(asked == 45);
    CHECK_FALSE(mm6r::rules::spellHolds(5, 10, rules, rollingEach({30})));
    CHECK_FALSE(mm6r::rules::spellHolds(5, std::nullopt, rules, rollingEach({0}))); // immune
    CHECK_FALSE(mm6r::rules::spellHolds(5, 200, rules, rollingEach({0})));
}

TEST_CASE("experienceShare parts the experience and adds Learning's percent") {
    const auto rules = mm6Combat();
    CHECK(mm6r::rules::experienceShare(100, 4, {}, rules) == 25);
    CHECK(mm6r::rules::experienceShare(101, 4, {}, rules) == 25);
    // Learning 3 at Basic: 9 + 3 = 12 percent; at Expert 9 + 6; at Master 9 + 9.
    CHECK(mm6r::rules::experienceShare(100, 1, {.level = 3, .mastery = Mastery::Basic}, rules) == 112);
    CHECK(mm6r::rules::experienceShare(100, 1, {.level = 3, .mastery = Mastery::Expert}, rules) == 115);
    CHECK(mm6r::rules::experienceShare(100, 1, {.level = 3, .mastery = Mastery::Master}, rules) == 118);
    CHECK(mm6r::rules::experienceShare(100, 0, {}, rules) == 0);
    // A Teacher's 10 percent, an Instructor's 15 on top of Learning's.
    CHECK(mm6r::rules::experienceShare(100, 1, {}, rules, 10) == 110);
    CHECK(mm6r::rules::experienceShare(100, 1, {.level = 3, .mastery = Mastery::Basic}, rules, 15) == 127);
}
