#include "mm6r/ui/label_info.h"

#include "mm6r/data/numbered_text.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/quick_reference.h"
#include "mm6r/ui/character_card.h"
#include "mm6r/ui/coloured_text.h"
#include "mm6r/ui/text_pattern.h"

#include <cstddef>
#include <format>
#include <utility>

namespace mm6r::ui {

namespace {

// GLOBAL.TXT (read from the exe): Condition, Day, Days, Experience, Hour,
// Hours, "You are eligible to train to %u.", Normal, Master, Expert, "You
// need %d more experience to train to level %d".
constexpr std::size_t kConditionText = 47;
constexpr std::size_t kDayText = 56;
constexpr std::size_t kDaysText = 57;
constexpr std::size_t kExperienceText = 83;
constexpr std::size_t kHourText = 109;
constexpr std::size_t kHoursText = 110;
constexpr std::size_t kEligibleText = 147;
constexpr std::size_t kNormalText = 431;
constexpr std::size_t kMasterText = 432;
constexpr std::size_t kExpertText = 433;
constexpr std::size_t kNeedText = 538;
// STATS.TXT (read from the exe): the rows of Condition and Experience.
constexpr std::size_t kConditionRow = 10;
constexpr std::size_t kExperienceRow = 14;
// GLOBAL.TXT: the statistics in their order.
constexpr std::array<std::size_t, 7> kStatTexts{144, 116, 163, 75, 1, 211, 136};
// The game's ticks in an hour (256 a minute) and the hours of a day.
constexpr std::uint64_t kTicksPerHour = 256ULL * 60ULL;
constexpr std::uint64_t kHoursPerDay = 24;

std::optional<std::size_t> number(std::string_view text) {
    const auto value = data::cellNumber(text);
    return value && *value >= 0 ? std::optional<std::size_t>(static_cast<std::size_t>(*value)) : std::nullopt;
}

constexpr std::size_t kTiers = 3;

std::optional<LabelInfo> classInfo(std::size_t row, const LabelInfoSource& source) {
    if (source.classNames == nullptr || source.classes == nullptr || row >= source.classNames->size() ||
        row >= source.classes->size()) {
        return std::nullopt;
    }
    return LabelInfo{.title = (*source.classNames)[row], .body = (*source.classes)[row], .rows = {}};
}

std::optional<LabelInfo> skillInfo(std::size_t index, bool masteries, const LabelInfoSource& source) {
    if (source.rules == nullptr || source.skills == nullptr || index >= source.rules->skills.size()) {
        return std::nullopt;
    }
    const auto& skill = source.rules->skills[index];
    if (skill.originalIndex == 0 || skill.originalIndex > source.skills->size()) {
        return std::nullopt;
    }
    const auto global = [&](std::size_t row) { return std::string(source.global->at(row)); };
    const auto& texts = (*source.skills)[skill.originalIndex - 1U];
    LabelInfo info{.title = global(static_cast<std::size_t>(skill.nameText)), .body = texts[0], .rows = {}};
    if (masteries) {
        info.rows = {{.label = global(kNormalText), .text = texts[1]},
                     {.label = global(kExpertText), .text = texts[2]},
                     {.label = global(kMasterText), .text = texts[3]}};
    }
    return info;
}

} // namespace

std::optional<LabelInfo> creationInfo(std::string_view what, const LabelInfoSource& source) {
    if (source.global == nullptr) {
        return std::nullopt;
    }
    const auto dot = what.find('.');
    if (dot == std::string_view::npos) {
        return std::nullopt;
    }
    const auto kind = what.substr(0, dot);
    auto rest = what.substr(dot + 1);
    constexpr std::string_view kMasteries = ".masteries";
    const bool masteries = rest.ends_with(kMasteries);
    if (masteries) {
        rest.remove_suffix(kMasteries.size());
    }
    const auto index = number(rest);
    if (!index) {
        return std::nullopt;
    }
    if (kind == "class") {
        return classInfo(*index * kTiers, source);
    }
    if (kind == "skill") {
        return skillInfo(*index, masteries, source);
    }
    if (kind != "stat" || source.stats == nullptr || *index >= kStatTexts.size() ||
        *index >= source.stats->size()) {
        return std::nullopt;
    }
    return LabelInfo{.title = std::string(source.global->at(kStatTexts.at(*index))),
                     .body = (*source.stats)[*index],
                     .rows = {}};
}

std::optional<LabelInfo> labelInfo(std::string_view command, const rules::Character& character,
                                   const Bindings& bindings, const LabelInfoSource& source) {
    constexpr std::string_view kInfo = "info.";
    if (!command.starts_with(kInfo) || source.global == nullptr) {
        return std::nullopt;
    }
    command.remove_prefix(kInfo.size());
    const auto global = [&](std::size_t row) { return std::string(source.global->at(row)); };
    const auto stat = [&](std::size_t row) -> std::optional<std::string> {
        if (source.stats == nullptr || row >= source.stats->size()) {
            return std::nullopt;
        }
        return (*source.stats)[row];
    };
    LabelInfo info;
    if (command == "condition") {
        const auto body = stat(kConditionRow);
        if (!body || source.rules == nullptr) {
            return std::nullopt;
        }
        info.title = global(kConditionText);
        info.body = *body + "\n";
        // Each condition the character has, the worst first: its name
        // coloured, the days and hours since it began (the exe's).
        for (const auto index : source.rules->conditionPriority) {
            if (index >= character.conditions.size() || index >= source.rules->conditions.size() ||
                character.conditions[index] == 0) {
                continue;
            }
            const auto began = static_cast<std::uint64_t>(character.conditions[index]);
            const auto hours = source.now > began ? (source.now - began) / kTicksPerHour : 0;
            const auto days = hours / kHoursPerDay;
            const auto hour = hours % kHoursPerDay;
            const auto severity =
                source.colours != nullptr ? rules::conditionSeverity(*source.colours, index) : std::string();
            const auto name = static_cast<std::size_t>(source.rules->conditions[index].nameText);
            info.body += " \n" + coloured(global(name), cardInk(severity)) + " - " +
                         filledPattern("%lu %s, %lu %s",
                                       {std::to_string(days), global(days == 1 ? kDayText : kDaysText),
                                        std::to_string(hour), global(hour == 1 ? kHourText : kHoursText)});
        }
        return info;
    }
    if (command == "experience") {
        const auto body = stat(kExperienceRow);
        if (!body) {
            return std::nullopt;
        }
        // Training wants the experience of the level the character is at:
        // 1000 × L(L + 1) / 2 (read from the exe).
        const auto level = static_cast<std::int64_t>(character.level);
        const auto wanted = source.trainingExperience * level * (level + 1) / 2;
        const auto next = std::to_string(level + 1);
        // Eligible: the highest level the experience reaches, not the next
        // alone (the user's design: the hall trains on level by level).
        auto highest = level + 1;
        while (source.trainingExperience > 0 &&
               character.experience >= source.trainingExperience * highest * (highest + 1) / 2) {
            ++highest;
        }
        const auto training =
            character.experience >= wanted
                ? filledPattern(global(kEligibleText), {std::to_string(highest)})
                : filledPattern(global(kNeedText), {std::to_string(wanted - character.experience), next});
        info.title = global(kExperienceText);
        info.body = std::format("{}\n \n{}", *body, training);
        return info;
    }
    if (command == "class") {
        // Class.txt has the tiers of a class in a row each (read from the exe).
        return classInfo((character.classLine * kTiers) + static_cast<std::size_t>(character.tier), source);
    }
    constexpr std::string_view kSkill = "skill.";
    if (command.starts_with(kSkill)) {
        const auto index = number(
            bindings(std::format("skills.{}.skill", command.substr(kSkill.size()))).value_or(std::string()));
        if (!index) {
            return std::nullopt;
        }
        return skillInfo(*index, /*masteries=*/true, source);
    }
    // info.<title>.<row>
    const auto dot = command.find('.');
    const auto title = number(command.substr(0, dot));
    const auto row = dot == std::string_view::npos ? std::nullopt : number(command.substr(dot + 1));
    const auto body = row ? stat(*row) : std::nullopt;
    if (!title || !body) {
        return std::nullopt;
    }
    info.title = global(*title);
    info.body = *body;
    return info;
}

} // namespace mm6r::ui
