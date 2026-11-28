#include "mm6r/rules/appraisal.h"

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <utility>

using mm6r::rules::AppraisalRules;
using mm6r::rules::Mastery;
using mm6r::rules::SkillLevel;

namespace {

AppraisalRules mm6Appraisal() {
    auto rules = mm6r::rules::loadAppraisalRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

constexpr std::uint32_t kScholar = 4;
constexpr std::uint32_t kSmith = 1;
constexpr std::uint32_t kArmorer = 2;
constexpr std::uint32_t kAlchemist = 3;

} // namespace

TEST_CASE("appraisal: the rules read from the exe") {
    const auto rules = mm6Appraisal();
    CHECK(rules.byMastery == std::array<int, 3>{1, 2, 3});
    REQUIRE(rules.identifiers.size() == 1);
    CHECK(rules.identifiers[0] == kScholar);
    CHECK(rules.repairers.size() == 3);
}

TEST_CASE("appraisal: the skill's level × its mastery's factor reaches the difficulty") {
    const auto rules = mm6Appraisal();
    CHECK(identifies(rules, 4, SkillLevel{.level = 4, .mastery = Mastery::Basic}, {}));
    CHECK_FALSE(identifies(rules, 5, SkillLevel{.level = 4, .mastery = Mastery::Basic}, {}));
    CHECK(identifies(rules, 8, SkillLevel{.level = 4, .mastery = Mastery::Expert}, {}));
    CHECK_FALSE(identifies(rules, 9, SkillLevel{.level = 4, .mastery = Mastery::Expert}, {}));
    CHECK(identifies(rules, 12, SkillLevel{.level = 4, .mastery = Mastery::Master}, {}));
    CHECK_FALSE(identifies(rules, 1, SkillLevel{}, {})); // without the skill
    CHECK(repairs(rules, 3, "Armor", SkillLevel{.level = 3, .mastery = Mastery::Basic}, {}));
    CHECK_FALSE(repairs(rules, 7, "Armor", SkillLevel{.level = 3, .mastery = Mastery::Expert}, {}));
}

TEST_CASE("appraisal: a hireling identifies everything, repairs the items of their profession") {
    const auto rules = mm6Appraisal();
    const std::array scholar{kScholar};
    CHECK(identifies(rules, 60, SkillLevel{}, scholar));
    const std::array smith{kSmith};
    CHECK(repairs(rules, 60, "Weapon", SkillLevel{}, smith));
    CHECK(repairs(rules, 60, "Missile", SkillLevel{}, smith));
    CHECK_FALSE(repairs(rules, 60, "Armor", SkillLevel{}, smith));
    const std::array armorer{kArmorer};
    CHECK(repairs(rules, 60, "Shield", SkillLevel{}, armorer));
    CHECK(repairs(rules, 60, "Boots", SkillLevel{}, armorer));
    CHECK_FALSE(repairs(rules, 60, "Ring", SkillLevel{}, armorer));
    const std::array alchemist{kAlchemist};
    CHECK(repairs(rules, 60, "Ring", SkillLevel{}, alchemist));
    CHECK(repairs(rules, 60, "WeaponW", SkillLevel{}, alchemist));
    CHECK(repairs(rules, 60, "Boots", SkillLevel{}, alchemist)); // the exe's: boots both
    CHECK_FALSE(repairs(rules, 60, "Weapon", SkillLevel{}, alchemist));
}

TEST_CASE("appraisal: the best skill of the party, its level × its mastery's factor") {
    const auto rules = mm6Appraisal();
    const std::array skills{SkillLevel{.level = 5, .mastery = Mastery::Basic},
                            SkillLevel{.level = 3, .mastery = Mastery::Expert},
                            SkillLevel{.level = 2, .mastery = Mastery::Master}};
    const auto best = mm6r::rules::bestSkill(rules, skills);
    CHECK(best.level == 3); // 6 over 5 and 6: the first of the best
    CHECK(best.mastery == Mastery::Expert);
    CHECK(mm6r::rules::bestSkill(rules, {}).level == 0);
}

TEST_CASE("appraisal: a rules file without the object is an error") {
    CHECK_FALSE(mm6r::rules::parseAppraisalRules("{}", "test").ok());
    CHECK_FALSE(mm6r::rules::parseAppraisalRules(
                    R"({"appraisal": {"byMastery": [1, 2], "identifiers": [], "repairers": []}})", "test")
                    .ok());
}
