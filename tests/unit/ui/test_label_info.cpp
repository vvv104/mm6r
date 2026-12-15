#include "mm6r/data/numbered_text.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/quick_reference.h"
#include "mm6r/ui/coloured_text.h"
#include "mm6r/ui/label_info.h"

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

using mm6r::ui::LabelInfoSource;

namespace {

mm6r::data::NumberedText global() {
    return mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("3\tWeak\r\n4\tDead\r\n47\tCondition\r\n56\tDay\r\n57\tDays\r\n"
                                    "83\tExperience\r\n109\tHour\r\n110\tHours\r\n144\tMight\r\n"
                                    "147\tYou are eligible to train to %u.\r\n271\tStaff\r\n"
                                    "431\tNormal\r\n432\tMaster\r\n433\tExpert\r\n"
                                    "538\tYou need %d more experience to train to level %d\r\n",
                                    "GLOBAL.TXT")
            .value());
}

struct Fixture {
    mm6r::data::NumberedText text = global();
    std::vector<std::string> stats;
    std::vector<std::string> classNames{"Knight", "Cavalier", "Champion"};
    std::vector<std::string> classes{"Knights fight.", "Cavaliers ride.", "Champions win."};
    std::vector<std::array<std::string, 4>> skills{{"A staff.", "Armor class.", "Faster.", "Stuns."}};
    mm6r::rules::CharacterRules rules;
    mm6r::rules::QuickReferenceRules colours;
    mm6r::rules::Character character;

    Fixture() {
        for (int row = 0; row < 25; ++row) {
            stats.push_back("Stat " + std::to_string(row));
        }
        rules.conditions = {{.key = "cursed", .statisticPercents = {}, .nameText = 0},
                            {.key = "weak", .statisticPercents = {}, .nameText = 3},
                            {.key = "dead", .statisticPercents = {}, .nameText = 4}};
        rules.conditionPriority = {2, 0, 1};
        mm6r::rules::SkillDef staff;
        staff.key = "staff";
        staff.originalIndex = 1;
        staff.category = mm6r::rules::SkillDef::Category::Weapon;
        staff.nameText = 271;
        rules.skills = {staff};
        colours.mild = {1};
        colours.grave = {2};
        character.level = 3;
        character.experience = 2000;
        character.classLine = 0;
        character.tier = 1;
    }
    [[nodiscard]] LabelInfoSource source(std::uint64_t now = 0) const {
        return {.global = &text,
                .stats = &stats,
                .classNames = &classNames,
                .classes = &classes,
                .skills = &skills,
                .rules = &rules,
                .colours = &colours,
                .trainingExperience = 1000,
                .now = now};
    }
};

mm6r::ui::Bindings noBindings() {
    return [](std::string_view) -> std::optional<std::string> { return std::nullopt; };
}

// What the label of `command` tells, which it must.
mm6r::ui::LabelInfo told(std::string_view command, const Fixture& f, const mm6r::ui::Bindings& bindings,
                         std::uint64_t now = 0) {
    const auto info = mm6r::ui::labelInfo(command, f.character, bindings, f.source(now));
    REQUIRE(info.has_value());
    return info.value_or(mm6r::ui::LabelInfo{});
}

} // namespace

TEST_CASE("labelInfo: a label's title of GLOBAL.TXT and body of STATS.TXT") {
    const Fixture f;
    const auto info = told("info.144.0", f, noBindings());
    CHECK(info.title == "Might");
    CHECK(info.body == "Stat 0");
    CHECK(info.rows.empty());
    CHECK_FALSE(mm6r::ui::labelInfo("info.144.99", f.character, noBindings(), f.source()).has_value());
    CHECK_FALSE(mm6r::ui::labelInfo("page.stats", f.character, noBindings(), f.source()).has_value());
}

TEST_CASE("labelInfo: the conditions the worst first, coloured, with the days and hours since") {
    Fixture f;
    constexpr std::uint64_t kHour = 256ULL * 60ULL;
    f.character.conditions[1] = static_cast<std::int64_t>(kHour);     // weak
    f.character.conditions[2] = static_cast<std::int64_t>(2 * kHour); // dead
    const auto now = kHour + (25 * kHour);                            // weak 1 day 1 hour, dead 1 day 0 hours
    const auto info = told("info.condition", f, noBindings(), now);
    CHECK(info.title == "Condition");
    const auto expected = "Stat 10\n \n" + mm6r::ui::coloured("Dead", 0xFF2300FF) + " - 1 Day, 0 Hours \n" +
                          mm6r::ui::coloured("Weak", 0x00FF00FF) + " - 1 Day, 1 Hour";
    CHECK(info.body == expected);
}

TEST_CASE("labelInfo: experience tells what training to the next level wants, or the highest it reaches") {
    Fixture f;
    auto info = told("info.experience", f, noBindings());
    CHECK(info.title == "Experience");
    CHECK(info.body == "Stat 14\n \nYou need 4000 more experience to train to level 4");
    f.character.experience = 6000;
    info = told("info.experience", f, noBindings());
    CHECK(info.body == "Stat 14\n \nYou are eligible to train to 4.");
    // From level 4 on wants 10000 in all: the highest level it reaches (the user's design).
    f.character.experience = 9999;
    CHECK(told("info.experience", f, noBindings()).body == "Stat 14\n \nYou are eligible to train to 4.");
    f.character.experience = 10000;
    CHECK(told("info.experience", f, noBindings()).body == "Stat 14\n \nYou are eligible to train to 5.");
}

TEST_CASE("labelInfo: the class of its tier with its description") {
    const Fixture f;
    const auto info = told("info.class", f, noBindings());
    CHECK(info.title == "Cavalier");
    CHECK(info.body == "Cavaliers ride.");
}

TEST_CASE("labelInfo: a skill shown on the page, its description and masteries") {
    const Fixture f;
    const mm6r::ui::Bindings bindings = [](std::string_view path) -> std::optional<std::string> {
        if (path == "skills.weapons.0.skill") {
            return "0";
        }
        return std::nullopt;
    };
    const auto info = told("info.skill.weapons.0", f, bindings);
    CHECK(info.title == "Staff");
    CHECK(info.body == "A staff.");
    REQUIRE(info.rows.size() == 3);
    CHECK(info.rows[0].label == "Normal");
    CHECK(info.rows[0].text == "Armor class.");
    CHECK(info.rows[1].label == "Expert");
    CHECK(info.rows[2].label == "Master");
    CHECK(info.rows[2].text == "Stuns.");
    CHECK_FALSE(mm6r::ui::labelInfo("info.skill.weapons.1", f.character, bindings, f.source()).has_value());
}
