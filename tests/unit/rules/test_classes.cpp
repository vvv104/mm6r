#include "mm6r/rules/classes.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <ostream>
#include <string>

using mm6r::rules::loadCharacterRules;
using mm6r::rules::parseCharacterRules;
using mm6r::rules::SkillAccess;
using mm6r::rules::Statistic;
using mm6r::rules::Statistics;

namespace {

constexpr const char* kRules = R"({
  "skills": [{"key": "staff", "originalIndex": 1}, {"key": "fire", "originalIndex": 2},
             {"key": "meditation", "originalIndex": 3}],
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
    REQUIRE(rules.skills.size() == 3);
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

TEST_CASE("parseCharacterRules names what is wrong") {
    CHECK(contextOf("{") == "a.json");
    CHECK(contextOf(with(R"("originalIndex": 2)", R"("originalIndex": 0)")) ==
          "a.json: skills[1].originalIndex");
    CHECK(contextOf(with(R"({"key": "fire")", R"({"key": "staff")")) == "a.json: skills[1].key");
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
    CHECK_FALSE(loadCharacterRules("no/such/rules.json").ok());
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
