#include "mm6r/rules/classes.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <ostream>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

using mm6r::rules::CharacterRules;
using mm6r::rules::ClassPointsBonus;
using mm6r::rules::loadCharacterRules;
using mm6r::rules::Mastery;
using mm6r::rules::parseCharacterRules;
using mm6r::rules::SkillAccess;
using mm6r::rules::SkillLevel;
using mm6r::rules::Statistic;
using mm6r::rules::Statistics;

namespace {

constexpr const char* kRules = R"({
  "maxSkillLevel": 60,
  "skills": [{"key": "staff", "originalIndex": 1}, {"key": "fire", "originalIndex": 2},
             {"key": "meditation", "originalIndex": 3,
              "classPoints": {"to": "spellPoints", "byMastery": [1, 2, 3]}},
             {"key": "bodybuilding", "originalIndex": 4,
              "classPoints": {"to": "hitPoints", "byMastery": [1, 2, 3]}}],
  "classes": [
    {"key": "fighter", "tiers": ["fighter", "veteran", "hero"],
     "hitPoints": {"base": 30, "perLevel": [4, 6, 8]},
     "spellPoints": {"base": 0, "perLevel": [0, 0, 0], "statistics": []},
     "startStatistics": {"might": 14, "intellect": 7, "personality": 7, "endurance": 14, "accuracy": 11,
                         "speed": 11, "luck": 9},
     "skills": {"staff": "start"}},
    {"key": "mystic", "tiers": ["mystic", "sage", "oracle"],
     "hitPoints": {"base": 20, "perLevel": [2, 3, 4]},
     "spellPoints": {"base": 10, "perLevel": [3, 4, 5], "statistics": ["intellect", "personality"]},
     "startStatistics": {"might": 7, "intellect": 14, "personality": 14, "endurance": 11, "accuracy": 7,
                         "speed": 11, "luck": 9},
     "skills": {"staff": "offered", "fire": "learned"}}],
  "statisticEffects": [[25, 5], [21, 4], [13, 0], [11, -1], [0, -6]]
})";

Statistics statistics(int might, int intellect, int personality, int endurance) {
    return {might, intellect, personality, endurance, 11, 11, 11};
}

// Skills of a character: `skill` at `level` and `mastery`, the rest none.
std::vector<SkillLevel> skills(const CharacterRules& rules,
                               std::initializer_list<std::tuple<std::string_view, int, Mastery>> known) {
    std::vector<SkillLevel> out(rules.skills.size());
    for (const auto& [key, level, mastery] : known) {
        const auto index = rules.skillIndex(key);
        REQUIRE(index >= 0);
        out[static_cast<std::size_t>(index)] = {.level = level, .mastery = mastery};
    }
    return out;
}

std::string contextOf(const std::string& json) {
    return parseCharacterRules(json, "a.json").error().context;
}

// kRules with `from` replaced by `to` once.
std::string with(const std::string& from, const std::string& to) {
    std::string json = kRules;
    const auto at = json.find(from);
    REQUIRE(at != std::string::npos);
    return json.replace(at, from.size(), to);
}

} // namespace

TEST_CASE("parseCharacterRules reads skills, classes and the effects of statistics") {
    const auto parsed = parseCharacterRules(kRules, "test.json");
    REQUIRE(parsed.ok());
    const auto& rules = parsed.value();
    CHECK(rules.maxSkillLevel == 60);
    REQUIRE(rules.skills.size() == 4);
    CHECK(rules.skills[0].classPoints.target == ClassPointsBonus::Target::None);
    CHECK(rules.skills[2].classPoints.target == ClassPointsBonus::Target::SpellPoints);
    CHECK(rules.skills[3].classPoints.target == ClassPointsBonus::Target::HitPoints);
    CHECK(rules.skills[3].classPoints.byMastery[2] == 3);
    CHECK(rules.skills[1].key == "fire");
    CHECK(rules.skills[1].originalIndex == 2);
    CHECK(rules.skillIndex("meditation") == 2);
    CHECK(rules.skillIndex("sword") == -1);
    REQUIRE(rules.classes.size() == 2);
    const auto* mystic = rules.findClass("mystic");
    REQUIRE(mystic != nullptr);
    CHECK(mystic->tiers[2] == "oracle");
    CHECK(mystic->hitPoints.perLevel[1] == 3);
    CHECK(mystic->spellPoints.base == 10);
    REQUIRE(mystic->spellStatistics.size() == 2);
    CHECK(mystic->spellStatistics[1] == Statistic::Personality);
    CHECK(mystic->startStatistics[static_cast<std::size_t>(Statistic::Intellect)] == 14);
    CHECK(rules.access(*mystic, "staff") == SkillAccess::Offered);
    CHECK(rules.access(*mystic, "fire") == SkillAccess::Learned);
    CHECK(rules.access(*mystic, "meditation") == SkillAccess::None);
    CHECK(rules.access(*mystic, "sword") == SkillAccess::None);
    CHECK(rules.access(*rules.findClass("fighter"), "staff") == SkillAccess::Start);
    CHECK(rules.findClass("thief") == nullptr);
}

TEST_CASE("the effect of a statistic is the step it reaches") {
    const auto rules = parseCharacterRules(kRules, "test.json").value();
    CHECK(rules.effectOf(30) == 5);
    CHECK(rules.effectOf(25) == 5);
    CHECK(rules.effectOf(24) == 4);
    CHECK(rules.effectOf(13) == 0);
    CHECK(rules.effectOf(12) == -1);
    CHECK(rules.effectOf(0) == -6);
    CHECK(rules.effectOf(-3) == -6);
}

TEST_CASE("hit and spell points grow with level, rank and statistics") {
    const auto rules = parseCharacterRules(kRules, "test.json").value();
    const auto& fighter = *rules.findClass("fighter");
    const auto& mystic = *rules.findClass("mystic");
    // HP: base + per level of the tier × (level + effect of Endurance).
    CHECK(rules.hitPoints(fighter, 0, 1, statistics(14, 7, 7, 21)) == 30 + (4 * (1 + 4)));
    CHECK(rules.hitPoints(fighter, 2, 10, statistics(14, 7, 7, 13)) == 30 + (8 * 10));
    CHECK(rules.hitPoints(mystic, 1, 3, statistics(7, 14, 14, 11)) == 20 + (3 * (3 - 1)));
    // SP: with the sum of the effects of the statistics of the class.
    CHECK(rules.spellPoints(mystic, 0, 1, statistics(7, 11, 25, 11)) == 10 + (3 * (1 - 1 + 5)));
    CHECK(rules.spellPoints(fighter, 0, 5, statistics(7, 25, 25, 11)) == 0);
}

TEST_CASE("a skill adds its level times the points of the class a level, by mastery") {
    const auto rules = parseCharacterRules(kRules, "test.json").value();
    const auto& mystic = *rules.findClass("mystic");
    const auto stats = statistics(7, 13, 13, 13); // every effect 0
    CHECK(rules.spellPoints(mystic, 0, 1, stats) == 10 + 3);
    CHECK(rules.spellPoints(mystic, 0, 1, stats, skills(rules, {{"meditation", 3, Mastery::Basic}})) ==
          10 + 3 + (3 * 3));
    // At tier 1 the class gets 4 SP and 3 HP a level; Expert doubles, Master triples.
    CHECK(rules.spellPoints(mystic, 1, 1, stats, skills(rules, {{"meditation", 3, Mastery::Expert}})) ==
          10 + 4 + (3 * 4 * 2));
    CHECK(rules.hitPoints(mystic, 1, 1, stats, skills(rules, {{"bodybuilding", 2, Mastery::Master}})) ==
          20 + 3 + (2 * 3 * 3));
    // Bodybuilding gives no SP, Meditation no HP, other skills nothing.
    CHECK(rules.spellPoints(
              mystic, 0, 1, stats,
              skills(rules, {{"bodybuilding", 5, Mastery::Basic}, {"staff", 5, Mastery::Master}})) == 10 + 3);
    CHECK(rules.hitPoints(mystic, 0, 1, stats, skills(rules, {{"meditation", 5, Mastery::Basic}})) == 20 + 2);
    // A list shorter than the skills is the skills before its end.
    const std::vector<SkillLevel> none;
    CHECK(rules.hitPoints(mystic, 0, 1, stats, none) == 20 + 2);
}

TEST_CASE("parseCharacterRules names what is wrong") {
    CHECK(contextOf("{") == "a.json");
    CHECK(contextOf(with(R"("originalIndex": 2)", R"("originalIndex": 0)")) ==
          "a.json: skills[1].originalIndex");
    CHECK(contextOf(with(R"({"key": "fire")", R"({"key": "staff")")) == "a.json: skills[1].key");
    CHECK(contextOf(with(R"("maxSkillLevel": 60)", R"("maxSkillLevel": 0)")) == "a.json: maxSkillLevel");
    CHECK(contextOf(with(R"("veteran", )", "")) == "a.json: classes[0].tiers");
    CHECK(contextOf(with("[4, 6, 8]", "[4, 6]")) == "a.json: classes[0].hitPoints.perLevel");
    CHECK(contextOf(with(R"(["intellect", "personality"])", R"(["wisdom"])")) ==
          "a.json: classes[1].spellPoints.statistics");
    CHECK(contextOf(with(R"("luck": 9},
     "skills": {"staff": "start"})",
                         R"("luck": 9},
     "skills": {"sword": "start"})")) == "a.json: classes[0].skills.sword");
    CHECK(contextOf(with(R"("fire": "learned")", R"("fire": "maybe")")) == "a.json: classes[1].skills.fire");
    CHECK(contextOf(with(R"("might": 14, )", "")) == "a.json: classes[0].startStatistics.might");
    CHECK(contextOf(with(R"({"key": "mystic")", R"({"key": "fighter")")) == "a.json: classes[1].key");
    CHECK(contextOf(with("[11, -1], [0, -6]", "[11, -1]")) == "a.json: statisticEffects");
    CHECK(contextOf(with("[21, 4], [13, 0]", "[13, 4], [21, 0]")) == "a.json: statisticEffects");
    CHECK(contextOf(with(R"("to": "spellPoints")", R"("to": "armorClass")")) ==
          "a.json: skills[2].classPoints.to");
    CHECK(contextOf(with(R"("byMastery": [1, 2, 3]}},)", R"("byMastery": [1, 2]}},)")) ==
          "a.json: skills[2].classPoints.byMastery");
    CHECK_FALSE(loadCharacterRules("no/such/rules.json").ok());
}

TEST_CASE("parseCharacterRules reads the effects of item bonuses") {
    using Target = mm6r::rules::ItemEffect::Target;
    const auto rules = parseCharacterRules(with(R"("statisticEffects")", R"("itemBonuses": {
        "standard": ["might", "hitPoints", "cold"],
        "special": {"2": {"luck": 10, "level": 5}, "4": {"armorClass": 3}}},
      "statisticEffects")"),
                                           "a.json");
    REQUIRE(rules.ok());
    const auto& bonuses = rules.value().itemBonuses;
    REQUIRE(bonuses.standard.size() == 3);
    CHECK(bonuses.standard[0].target == Target::Statistic);
    CHECK(bonuses.standard[0].index == static_cast<std::size_t>(Statistic::Might));
    CHECK(bonuses.standard[1].target == Target::HitPoints);
    CHECK(bonuses.standard[2].target == Target::Resistance);
    CHECK(bonuses.standard[2].index == 1); // as in saves: fire, cold, ...
    REQUIRE(bonuses.special.size() == 4);
    CHECK(bonuses.special[0].empty());
    REQUIRE(bonuses.special[1].size() == 2);
    CHECK(bonuses.special[1][0].target == Target::Level);
    CHECK(bonuses.special[1][0].amount == 5);
    CHECK(bonuses.special[1][1].index == static_cast<std::size_t>(Statistic::Luck));
    CHECK(bonuses.special[1][1].amount == 10);
    CHECK(bonuses.special[3][0].target == Target::ArmorClass);

    CHECK(contextOf(with(R"("statisticEffects")", R"("itemBonuses": {"standard": ["wisdom"]},
      "statisticEffects")")) == "a.json: itemBonuses.standard[0]");
    CHECK(contextOf(with(R"("statisticEffects")", R"("itemBonuses": {"special": {"0": {"luck": 1}}},
      "statisticEffects")")) == "a.json: itemBonuses.special.0");
    CHECK(contextOf(with(R"("statisticEffects")", R"("itemBonuses": {"special": {"1": {"luck": "x"}}},
      "statisticEffects")")) == "a.json: itemBonuses.special.1.luck");
}

TEST_CASE("rules/mm6.json has the classes of the exe") {
    const auto loaded = loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(loaded.ok());
    const auto& rules = loaded.value();
    CHECK(rules.skills.size() == 31);
    REQUIRE(rules.classes.size() == 6);
    CHECK(rules.classes[0].key == "knight");
    CHECK(rules.classes[5].key == "druid");
    // Measured in the original (08): a Paladin with Endurance 21 has 40 HP at
    // level 1, a Sorcerer with Intellect 25 28 SP, a Druid with Intellect 12
    // and Personality 25 25 SP.
    CHECK(rules.hitPoints(*rules.findClass("paladin"), 0, 1, statistics(14, 7, 14, 21)) == 40);
    CHECK(rules.spellPoints(*rules.findClass("sorcerer"), 0, 1, statistics(7, 25, 9, 11)) == 28);
    CHECK(rules.spellPoints(*rules.findClass("druid"), 0, 1, statistics(7, 12, 25, 11)) == 25);
    // Seen on the creation screen: Meditation is offered to a Druid, not to an Archer.
    CHECK(rules.access(*rules.findClass("druid"), "meditation") == SkillAccess::Offered);
    CHECK(rules.access(*rules.findClass("archer"), "meditation") == SkillAccess::Learned);
    CHECK(rules.effectOf(500) == 30);
    CHECK(rules.effectOf(0) == -6);
}

TEST_CASE("rules/mm6.json gives the HP and SP of the original's skills and promotions") {
    const auto rules = loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value();
    // Read in the original from saves of the Quick Start party at level 1
    // with these skills and classes (08). Endurance 15 has the effect 1.
    const Statistics roderick{17, 5, 15, 15, 15, 13, 6};
    const auto& paladin = *rules.findClass("paladin");
    const auto basic =
        skills(rules, {{"bodybuilding", 1, Mastery::Basic}, {"meditation", 1, Mastery::Basic}});
    CHECK(rules.hitPoints(paladin, 0, 1, roderick, basic) == 34);
    CHECK(rules.spellPoints(paladin, 0, 1, roderick, basic) == 8);
    CHECK(rules.hitPoints(paladin, 1, 1, roderick, basic) == 37);
    CHECK(rules.spellPoints(paladin, 1, 1, roderick, basic) == 11);
    CHECK(rules.hitPoints(paladin, 2, 1, roderick, basic) == 40);
    CHECK(rules.spellPoints(paladin, 2, 1, roderick, basic) == 14);
    const auto mastered =
        skills(rules, {{"bodybuilding", 1, Mastery::Expert}, {"meditation", 1, Mastery::Master}});
    CHECK(rules.hitPoints(paladin, 0, 1, roderick, mastered) == 37);
    CHECK(rules.spellPoints(paladin, 0, 1, roderick, mastered) == 10);
    const Statistics serena{11, 7, 17, 15, 13, 11, 12};
    const auto& cleric = *rules.findClass("cleric");
    const auto serenaSkills =
        skills(rules, {{"bodybuilding", 1, Mastery::Master}, {"meditation", 3, Mastery::Expert}});
    CHECK(rules.hitPoints(cleric, 0, 1, serena, serenaSkills) == 30);
    CHECK(rules.spellPoints(cleric, 0, 1, serena, serenaSkills) == 37);
    const Statistics zoltan{11, 17, 7, 15, 13, 13, 9};
    const auto& sorcerer = *rules.findClass("sorcerer");
    const auto zoltanSkills =
        skills(rules, {{"bodybuilding", 5, Mastery::Basic}, {"meditation", 1, Mastery::Basic}});
    CHECK(rules.hitPoints(sorcerer, 1, 1, zoltan, zoltanSkills) == 41);
    CHECK(rules.spellPoints(sorcerer, 1, 1, zoltan, zoltanSkills) == 26);
    CHECK(rules.hitPoints(sorcerer, 2, 1, zoltan, zoltanSkills) == 48);
    CHECK(rules.spellPoints(sorcerer, 2, 1, zoltan, zoltanSkills) == 30);
    // Druids: the effects of Intellect and Personality are summed (0 + 1, −1 + 0).
    const auto& druid = *rules.findClass("druid");
    CHECK(rules.spellPoints(druid, 0, 1, Statistics{11, 13, 15, 15, 13, 11, 12}) == 16);
    CHECK(rules.spellPoints(druid, 0, 1, Statistics{11, 11, 13, 15, 13, 13, 9}) == 10);
}
