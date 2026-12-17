#include "mm6r/data/tab_table.h"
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

mm6r::rules::CastingRules mm6Casting() {
    const auto rules = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(rules.ok());
    return rules.value().casting;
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

TEST_CASE("rules: a monster's damage by its attack, each with its own bonus, a spell as the party's at its "
          "skill (the user's decisions)") {
    const auto casting = mm6Casting();
    const auto kind = goblin();
    using mm6r::rules::monsterDamage;
    // 2d4 + 1: rolls 3 and 1 are 4 and 2.
    CHECK(monsterDamage(casting, kind, MonsterAttack::First, 0, 50, rollingEach({3, 1})) == 7);
    // 1d6 + its own bonus 9 (the exe's adds the first's 1).
    CHECK(monsterDamage(casting, kind, MonsterAttack::Second, 0, 50, rollingEach({5})) == 15);
    // Fire Bolt (4) at skill 4: 4d4, no attack's bonus.
    CHECK(monsterDamage(casting, kind, MonsterAttack::Spell, 4, 50, rollingEach({1, 1, 1, 1})) == 8);
    // Cold Beam (24): 2d3 whatever the skill.
    CHECK(monsterDamage(casting, kind, MonsterAttack::Spell, 24, 50, rollingEach({2, 2})) == 6);
    // A spell of no damage (Paralyze) hurts nothing.
    CHECK(monsterDamage(casting, kind, MonsterAttack::Spell, 86, 50, rollingEach({1})) == 0);
}

TEST_CASE("rules: a monster's blow reaches one able character at random, a burst every one standing") {
    const auto ruleset = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(ruleset.ok());
    const auto& harm = ruleset.value().harm;
    std::vector<mm6r::rules::Character> party(4);
    party[0].conditions.at(harm.dead) = 1;
    party[1].conditions.at(harm.asleep) = 1;      // asleep, still struck
    party[2].conditions.at(harm.unconscious) = 1; // out, but a burst reaches it
    CHECK(mm6r::rules::monsterTargets(harm, {}, "", party, false, rollingEach({0})) ==
          std::vector<std::size_t>{1});
    CHECK(mm6r::rules::monsterTargets(harm, {}, "", party, false, rollingEach({1})) ==
          std::vector<std::size_t>{3});
    CHECK(mm6r::rules::monsterTargets(harm, {}, "", party, true, rollingEach({})) ==
          std::vector<std::size_t>{1, 2, 3});
    for (auto& one : party) {
        one.conditions.at(harm.dead) = 1;
    }
    // None able: the first, as the exe.
    CHECK(mm6r::rules::monsterTargets(harm, {}, "", party, false, rollingEach({})) ==
          std::vector<std::size_t>{0});
}

TEST_CASE("rules: a monster strikes one able of the first of its preferences met, by class line and sex (the "
          "user's decision on the exe's order)") {
    const auto ruleset = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(ruleset.ok());
    const auto& harm = ruleset.value().harm;
    const auto& rules = ruleset.value().monsterBlows;
    REQUIRE(rules.preferences.size() == 8);
    std::vector<mm6r::rules::Character> party(4);
    // A knight promoted to Champion, a cleric, a female sorcerer, a female paladin.
    party[0].classLine = 0;
    party[0].tier = 2;
    party[1].classLine = 1;
    party[2].classLine = 2;
    party[2].sex = 1;
    party[3].classLine = 3;
    party[3].sex = 1;
    using mm6r::rules::monsterTargets;
    // K: the champion, whatever the roll.
    CHECK(monsterTargets(harm, rules, "K", party, false, rollingEach({3})) == std::vector<std::size_t>{0});
    // "P,C": the paladin first.
    CHECK(monsterTargets(harm, rules, "P,C", party, false, rollingEach({1})) == std::vector<std::size_t>{3});
    // With the paladin dead, the cleric.
    party[3].conditions.at(harm.dead) = 1;
    CHECK(monsterTargets(harm, rules, "\"P,C\"", party, false, rollingEach({1})) ==
          std::vector<std::size_t>{1});
    // F: one of the women able, the sorcerer.
    CHECK(monsterTargets(harm, rules, "F", party, false, rollingEach({1})) == std::vector<std::size_t>{2});
    // M: one of the two men.
    CHECK(monsterTargets(harm, rules, "M", party, false, rollingEach({1})) == std::vector<std::size_t>{1});
    // None of its liking (an archer, a druid), or digits: any able.
    CHECK(monsterTargets(harm, rules, "A", party, false, rollingEach({2})) == std::vector<std::size_t>{2});
    CHECK(monsterTargets(harm, rules, "4", party, false, rollingEach({1})) == std::vector<std::size_t>{1});
    // A burst: every one standing, whatever the liking.
    CHECK(monsterTargets(harm, rules, "K", party, true, rollingEach({})) ==
          std::vector<std::size_t>{0, 1, 2});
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

namespace {

mm6r::data::ItemTable specialItems() {
    const auto table =
        mm6r::data::TabTable::parse("Item #\tPic File\tName\tValue\r\n"
                                    "1\ts\tSword\t50\tWeapon\tSword\t3d3\t4\t\t1\r\n"
                                    "2\tc\tChain\t50\tArmor\tChain\t10\t2\tRelic\t1\r\n"
                                    "3\tsh\tShield\t50\tShield\tShield\t4\t0\t\t1\r\n"
                                    "200\ta\tArtifact\t50\tWeapon\tSword\t3d3\t4\tArtifact\t1\r\n",
                                    "ITEMS.TXT")
            .value();
    return mm6r::data::ItemTable::parse(table);
}

// A character holding a sword and a shield, in chain armor, with a sword
// and an artifact in the bag.
mm6r::rules::Character armed() {
    using mm6r::rules::EquipmentSlot;
    mm6r::rules::Character one;
    one.items = {{.number = 1}, {.number = 3}, {.number = 2}, {.number = 1}, {.number = 200}};
    one.equipment.at(static_cast<std::size_t>(EquipmentSlot::MainHand)) = 1;
    one.equipment.at(static_cast<std::size_t>(EquipmentSlot::OffHand)) = 2;
    one.equipment.at(static_cast<std::size_t>(EquipmentSlot::Armor)) = 3;
    one.inventory.at(0) = 4;
    one.inventory.at(1) = -4;
    one.inventory.at(5) = 5;
    one.hitPoints = 20;
    one.spellPoints = 10;
    return one;
}

const MonsterBlowRules::Special& specialOf(const MonsterBlowRules& rules, const char* bonus) {
    MonsterKind kind;
    kind.bonus = bonus;
    const auto* special = mm6r::rules::monsterSpecial(rules, kind);
    REQUIRE(special != nullptr);
    return *special;
}

} // namespace

TEST_CASE("rules: a monster's special is the first word of the exe's in its bonus cell") {
    const auto rules = mm6Blows();
    CHECK(specialOf(rules, "Poison2").condition == 8);
    CHECK(specialOf(rules, "Affraid").condition == 3);
    CHECK(specialOf(rules, "BrkArmor").breaks == "armor");
    // The sparks over the face, by the exe's case of each (0x481a00).
    CHECK(specialOf(rules, "Affraid").spark == "dm01");
    CHECK(specialOf(rules, "Insane").spark == "dm04");
    CHECK(specialOf(rules, "Stone").spark == "over04");
    CHECK(specialOf(rules, "Steal").spark == "dm03");
    CHECK(specialOf(rules, "DrainSP").spark == "over05");
    CHECK(specialOf(rules, "Stone").keptSpark == "over01"); // the exe's overlay 0
    CHECK(specialOf(rules, "Poison1").keptSpark.empty());
    for (const auto& special : rules.specials) {
        CAPTURE(special.word);
        CHECK_FALSE(special.spark.empty());
    }
    MonsterKind none;
    none.bonus = "0";
    CHECK(mm6r::rules::monsterSpecial(rules, none) == nullptr);
    none.bonus = "Pois2"; // a cell of the data no word of the exe's matches
    CHECK(mm6r::rules::monsterSpecial(rules, none) == nullptr);
}

TEST_CASE("rules: a special lands when random(R + Luck + 30) is below 30, as the exe") {
    const auto rules = mm6Blows();
    const auto items = specialItems();
    const auto& curse = specialOf(rules, "Curse");
    mm6r::rules::SpecialResists resists;
    resists.statistics.at(static_cast<std::size_t>(mm6r::rules::Statistic::Personality)) = 5;
    resists.luck = 2;
    auto one = armed();
    // 37 to roll in: 30 and up resisted.
    CHECK_FALSE(mm6r::rules::strikeSpecial(rules, curse, items, resists, one, 100, rollingEach({30})).landed);
    CHECK(one.conditions.at(0) == 0);
    const auto struck = mm6r::rules::strikeSpecial(rules, curse, items, resists, one, 100, rollingEach({29}));
    CHECK(struck.landed);
    CHECK(struck.reaction == 30);
    CHECK(struck.sound == 221);
    CHECK(one.conditions.at(0) == 100);
    // Begun already: its time stays.
    CHECK(mm6r::rules::strikeSpecial(rules, curse, items, resists, one, 200, rollingEach({0})).landed);
    CHECK(one.conditions.at(0) == 100);
}

TEST_CASE("rules: a spell kept off by the resistance to Magic and Luck lands as a special does, as the exe") {
    const auto rules = mm6Blows();
    CHECK(rules.dispelResist == "magic");
    mm6r::rules::SpecialResists resists;
    CHECK(mm6r::rules::specialLands(rules, "magic", resists, rollingEach({29})));
    resists.resistances.at(4) = 15;
    resists.luck = 5;
    // 50 to roll in: 30 and up resisted.
    CHECK(mm6r::rules::specialLands(rules, "magic", resists, rollingEach({29})));
    CHECK_FALSE(mm6r::rules::specialLands(rules, "magic", resists, rollingEach({30})));
    CHECK(mm6r::rules::specialLands(rules, "fire", {}, rollingEach({49})));
}

TEST_CASE("rules: mm6's monsters' spells lay a curse on every one and slay as the special of death") {
    const auto rules = mm6Blows();
    REQUIRE(rules.spellLays.contains(91));
    const auto* curse = mm6r::rules::specialNamed(rules, rules.spellLays.at(91));
    REQUIRE(curse != nullptr);
    CHECK(curse->condition == 0);
    const auto* death = mm6r::rules::specialNamed(rules, rules.spellSlays);
    REQUIRE(death != nullptr);
    CHECK(death->condition == 14);
    CHECK(mm6r::rules::specialNamed(rules, "nothing") == nullptr);
}

TEST_CASE(
    "rules: death and eradication take the hit and spell points; an unconscious one is eradicated too") {
    const auto rules = mm6Blows();
    const auto items = specialItems();
    auto one = armed();
    one.conditions.at(13) = 50; // unconscious
    CHECK(mm6r::rules::strikeSpecial(rules, specialOf(rules, "Errad"), items, {}, one, 100, rollingEach({0}))
              .landed);
    CHECK(one.conditions.at(16) == 100);
    CHECK(one.hitPoints == 0);
    CHECK(one.spellPoints == 0);
}

TEST_CASE("rules: an item worn of the special or the number kept off keeps a special off; a broken one not") {
    const auto rules = mm6Blows();
    const auto items = specialItems();
    auto one = armed();
    one.items.at(2).special = 21; // the chain keeps off poison
    const auto kept =
        mm6r::rules::strikeSpecial(rules, specialOf(rules, "Poison1"), items, {}, one, 100, rollingEach({0}));
    CHECK(kept.landed);
    CHECK(kept.reaction == -1);
    CHECK(kept.spark.empty()); // none shown (found in the exe: 0x480f72)
    CHECK(one.conditions.at(6) == 0);
    one.items.at(2).flags |= mm6r::rules::kBroken;
    const auto hit =
        mm6r::rules::strikeSpecial(rules, specialOf(rules, "Poison1"), items, {}, one, 100, rollingEach({0}));
    CHECK(hit.reaction == 27);
    CHECK(hit.spark == "dm02");
    CHECK(one.conditions.at(6) == 100);
}

TEST_CASE("rules: breaking resists by three times the item's bonus and material; theft takes from the bag") {
    const auto rules = mm6Blows();
    const auto items = specialItems();
    auto one = armed();
    // The armor breaks: picks are the shield (bonus 0), the chain (2 + relic 2).
    // Picked the chain (1), R = 12: 42 to roll in, 29 lands.
    CHECK(mm6r::rules::strikeSpecial(rules, specialOf(rules, "BrkArmor"), items, {}, one, 0,
                                     rollingEach({1, 29}))
              .sound == 47);
    CHECK((one.items.at(2).flags & mm6r::rules::kBroken) != 0);
    CHECK((one.items.at(1).flags & mm6r::rules::kBroken) == 0);
    // Weapons: only the sword held (the shield is not one).
    CHECK(mm6r::rules::strikeSpecial(rules, specialOf(rules, "BrkWeapon"), items, {}, one, 0,
                                     rollingEach({0, 0}))
              .landed);
    CHECK((one.items.at(0).flags & mm6r::rules::kBroken) != 0);
    // Anything: the sword in the bag and the shield are left (the artifact's
    // number is too high, the rest broken).
    CHECK(
        mm6r::rules::strikeSpecial(rules, specialOf(rules, "BrkItem"), items, {}, one, 0, rollingEach({1, 0}))
            .landed);
    CHECK((one.items.at(3).flags & mm6r::rules::kBroken) != 0);
    // A theft: the sword in the bag, not the artifact.
    CHECK(mm6r::rules::strikeSpecial(rules, specialOf(rules, "Steal"), items, {}, one, 0, rollingEach({0, 0}))
              .landed);
    CHECK(one.inventory.at(0) == 0);
    CHECK(one.inventory.at(5) == 5);
    // Nothing left to steal: nothing happens.
    CHECK_FALSE(
        mm6r::rules::strikeSpecial(rules, specialOf(rules, "Steal"), items, {}, one, 0, rollingEach({0}))
            .landed);
}

TEST_CASE("rules: an arrow or a laser is halved by Shield, a special, an armor and a hand item") {
    const auto ruleset = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(ruleset.ok());
    const auto& rules = ruleset.value().monsterBlows;
    const auto& characterRules = ruleset.value().characters;
    auto one = armed();
    CHECK(mm6r::rules::missileHalvings(rules, characterRules, one) == 0);
    one.buffs.at(*characterRules.buffs.slot("shield")).expires = 1000;
    one.items.at(1).special = 36;
    CHECK(mm6r::rules::missileHalvings(rules, characterRules, one) == 2);
    one.items.at(0).number = 423;
    CHECK(mm6r::rules::missileHalvings(rules, characterRules, one) == 3);
}

TEST_CASE("rules: a monster's attack hurts by its word, a spell by its own kind (the user's decision)") {
    const auto rules = mm6Blows();
    const auto casting = mm6Casting();
    auto kind = goblin();
    CHECK(mm6r::rules::monsterDamageKind(rules, casting, kind, MonsterAttack::First, "") == 0);
    CHECK(mm6r::rules::monsterDamageKind(rules, casting, kind, MonsterAttack::Second, "") == 2);
    CHECK(mm6r::rules::monsterDamageKind(rules, casting, kind, MonsterAttack::Spell, "Fire") == 2);
    CHECK(mm6r::rules::monsterDamageKind(rules, casting, kind, MonsterAttack::Spell, "Elec") == 3);
    CHECK(mm6r::rules::monsterDamageKind(rules, casting, kind, MonsterAttack::Spell, "Magic") == 1);
    CHECK(mm6r::rules::monsterDamageKind(rules, casting, kind, MonsterAttack::Spell, "Phys") == 0);
    const std::vector<std::pair<const char*, int>> words{{"Magic", 1}, {"Elec", 3}, {"Cold", 4},
                                                         {"Pois", 5},  {"Ener", 6}, {"Phys", 0}};
    for (const auto& [word, expected] : words) {
        kind.attack.type = word;
        CHECK(mm6r::rules::monsterDamageKind(rules, casting, kind, MonsterAttack::First, "") == expected);
    }
    kind.attack.type = "Strange";
    CHECK(mm6r::rules::monsterDamageKind(rules, casting, kind, MonsterAttack::First, "") == -1);
}
