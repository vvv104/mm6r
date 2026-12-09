#include "mm6r/rules/monster_blows.h"
#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <memory>
#include <vector>

using mm6r::data::MonsterKind;
using mm6r::rules::MonsterAttack;
using mm6r::rules::MonsterBlowRules;

namespace {

MonsterBlowRules mm6Blows() {
    const auto rules = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(rules.ok());
    return rules.value().monsterBlows;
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

MonsterKind goblin() {
    MonsterKind kind;
    kind.level = 3;
    kind.attack = {.type = "Phys", .damage = {.count = 2, .sides = 4, .bonus = 1}, .missile = "0"};
    kind.secondAttack = {.type = "Fire", .damage = {.count = 1, .sides = 6, .bonus = 9}, .missile = "0"};
    kind.spell = "Fire Bolt";
    kind.spellSkill = 4;
    return kind;
}

} // namespace

TEST_CASE("rules: mm6 reads the monsters' blows of the exe") {
    const auto rules = mm6Blows();
    CHECK(rules.hitBase == 10);
    CHECK(rules.hitLevelTimes == 2);
    CHECK(rules.hitAbove == 5);
    CHECK(rules.cursedMissPercent == 50);
    CHECK(rules.spellSides == 2);
    CHECK(rules.spellKind == 2);
    CHECK(rules.rolledObjects == std::vector<std::uint16_t>{500, 590});
    CHECK(rules.metalSounds.size() == 4);
    CHECK(rules.fleshSounds.size() == 4);
    CHECK(rules.reach == doctest::Approx(5152.0f));
    CHECK(rules.areaObjects.size() == 7);
    CHECK(rules.areaReach == doctest::Approx(544.0f));
}

TEST_CASE("rules: a monster hits when 1 + random(AC + 2 x level + 10) is above AC + 5, as the exe") {
    const auto rules = mm6Blows();
    // AC 10, level 3: random(26) + 1 > 15.
    CHECK_FALSE(mm6r::rules::monsterHits(rules, 10, 3, rollingEach({14})));
    CHECK(mm6r::rules::monsterHits(rules, 10, 3, rollingEach({15})));
    CHECK(mm6r::rules::monsterHits(rules, 10, 3, rollingEach({25})));
}

TEST_CASE(
    "rules: a monster's damage by its attack: the second with the first's bonus, a spell in d2, as the exe") {
    const auto rules = mm6Blows();
    const auto kind = goblin();
    // 2d4 + 1: rolls 3 and 1 are 4 and 2.
    CHECK(mm6r::rules::monsterDamage(rules, kind, MonsterAttack::First, 0, rollingEach({3, 1})) == 7);
    // 1d6 + the first's bonus 1 (its own 9 never counts).
    CHECK(mm6r::rules::monsterDamage(rules, kind, MonsterAttack::Second, 0, rollingEach({5})) == 7);
    // Fire Bolt (4): one d2 + 1.
    CHECK(mm6r::rules::monsterDamage(rules, kind, MonsterAttack::Spell, 4, rollingEach({1})) == 3);
    // Cold Beam (24): skill 4 d2 + 1.
    CHECK(mm6r::rules::monsterDamage(rules, kind, MonsterAttack::Spell, 24, rollingEach({1, 1, 1, 1})) == 9);
}

TEST_CASE("rules: a monster's blow reaches one able character at random, a burst every one standing") {
    const auto ruleset = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(ruleset.ok());
    const auto& harm = ruleset.value().harm;
    std::vector<mm6r::rules::Character> party(4);
    party[0].conditions.at(harm.dead) = 1;
    party[1].conditions.at(harm.asleep) = 1;      // asleep, still struck
    party[2].conditions.at(harm.unconscious) = 1; // out, but a burst reaches it
    CHECK(mm6r::rules::monsterTargets(harm, party, false, rollingEach({0})) == std::vector<std::size_t>{1});
    CHECK(mm6r::rules::monsterTargets(harm, party, false, rollingEach({1})) == std::vector<std::size_t>{3});
    CHECK(mm6r::rules::monsterTargets(harm, party, true, rollingEach({})) ==
          std::vector<std::size_t>{1, 2, 3});
    for (auto& one : party) {
        one.conditions.at(harm.dead) = 1;
    }
    // None able: the first, as the exe.
    CHECK(mm6r::rules::monsterTargets(harm, party, false, rollingEach({})) == std::vector<std::size_t>{0});
}

TEST_CASE(
    "rules: a blow sounds on metal armor as metal, else on the flesh; it puts off acting by Endurance") {
    const auto rules = mm6Blows();
    mm6r::data::Item plate;
    plate.skillGroup = "Plate";
    mm6r::data::Item leather;
    leather.skillGroup = "Leather";
    CHECK(mm6r::rules::blowSound(rules, &plate, rollingEach({2})) == 107);
    CHECK(mm6r::rules::blowSound(rules, &leather, rollingEach({0})) == 108);
    CHECK(mm6r::rules::blowSound(rules, nullptr, rollingEach({3})) == 44);
    CHECK(mm6r::rules::blowRecovery(rules, 0) == 42);
    CHECK(mm6r::rules::blowRecovery(rules, 5) == 31);
}

TEST_CASE("rules: a monster's attack hurts by its word, a spell by the exe's kind") {
    const auto rules = mm6Blows();
    auto kind = goblin();
    CHECK(mm6r::rules::monsterDamageKind(rules, kind, MonsterAttack::First) == 0);
    CHECK(mm6r::rules::monsterDamageKind(rules, kind, MonsterAttack::Second) == 2);
    CHECK(mm6r::rules::monsterDamageKind(rules, kind, MonsterAttack::Spell) == 2);
    const std::vector<std::pair<const char*, int>> words{{"Magic", 1}, {"Elec", 3}, {"Cold", 4},
                                                         {"Pois", 5},  {"Ener", 6}, {"Phys", 0}};
    for (const auto& [word, expected] : words) {
        kind.attack.type = word;
        CHECK(mm6r::rules::monsterDamageKind(rules, kind, MonsterAttack::First) == expected);
    }
    kind.attack.type = "Strange";
    CHECK(mm6r::rules::monsterDamageKind(rules, kind, MonsterAttack::First) == -1);
}
