#include "mm6r/rules/classes.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <optional>
#include <string>
#include <utility>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

constexpr std::array<std::string_view, kStatistics> kStatisticKeys = {
    "might", "intellect", "personality", "endurance", "accuracy", "speed", "luck"};

constexpr std::array<std::pair<std::string_view, SkillAccess>, 3> kAccessKeys = {{
    {"start", SkillAccess::Start},
    {"offered", SkillAccess::Offered},
    {"learned", SkillAccess::Learned},
}};

std::optional<Statistic> statisticOf(std::string_view key) {
    const auto found = std::ranges::find(kStatisticKeys, key);
    if (found == kStatisticKeys.end()) {
        return std::nullopt;
    }
    return static_cast<Statistic>(found - kStatisticKeys.begin());
}

bool isKey(const nlohmann::json& value) {
    return value.is_string() && !value.get<std::string>().empty();
}

// Three whole numbers, at least 0, into `out`.
bool readTriple(const nlohmann::json& value, std::array<int, 3>& out) {
    if (!value.is_array() || value.size() != out.size()) {
        return false;
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (!value[i].is_number_unsigned()) {
            return false;
        }
        out[i] = value[i].get<int>();
    }
    return true;
}

// `hitPoints` or `spellPoints` of a class at `where`.
Result<PointsDef> readPoints(const nlohmann::json& value, const std::string& where) {
    if (!value.is_object()) {
        return makeError("an object is required", where);
    }
    PointsDef points;
    const auto base = value.find("base");
    if (base == value.end() || !base->is_number_unsigned()) {
        return makeError("a whole number is required", where + ".base");
    }
    points.base = base->get<int>();
    const auto perLevel = value.find("perLevel");
    if (perLevel == value.end() || !readTriple(*perLevel, points.perLevel)) {
        return makeError("three whole numbers are required, one a tier", where + ".perLevel");
    }
    return points;
}

Result<std::vector<SkillDef>> readSkills(const nlohmann::json& root, std::string_view source) {
    const auto skills = root.find("skills");
    if (skills == root.end() || !skills->is_array()) {
        return makeError("an array is required", std::format("{}: skills", source));
    }
    std::vector<SkillDef> result;
    for (std::size_t i = 0; i < skills->size(); ++i) {
        const auto& entry = (*skills)[i];
        const auto where = [&](std::string_view key) {
            return std::format("{}: skills[{}].{}", source, i, key);
        };
        if (!entry.is_object()) {
            return makeError("an object is required", std::format("{}: skills[{}]", source, i));
        }
        const auto key = entry.find("key");
        if (key == entry.end() || !isKey(*key)) {
            return makeError("a key is required", where("key"));
        }
        const auto name = key->get<std::string>();
        if (std::ranges::any_of(result, [&](const SkillDef& skill) { return skill.key == name; })) {
            return makeError("the key is used twice", where("key"));
        }
        const auto index = entry.find("originalIndex");
        if (index == entry.end() || !index->is_number_unsigned() || index->get<unsigned>() == 0 ||
            index->get<unsigned>() > 0xFFFFU) {
            return makeError("a positive row of SKILLDES.TXT is required", where("originalIndex"));
        }
        SkillDef skill{.key = name, .originalIndex = index->get<std::uint16_t>(), .classPoints = {}};
        const auto bonus = entry.find("classPoints");
        if (bonus != entry.end()) {
            if (!bonus->is_object()) {
                return makeError("an object is required", where("classPoints"));
            }
            const auto to = bonus->find("to");
            const auto target =
                (to == bonus->end() || !to->is_string()) ? std::string() : to->get<std::string>();
            if (target == "hitPoints") {
                skill.classPoints.target = ClassPointsBonus::Target::HitPoints;
            } else if (target == "spellPoints") {
                skill.classPoints.target = ClassPointsBonus::Target::SpellPoints;
            } else {
                return makeError("hitPoints or spellPoints is required", where("classPoints.to"));
            }
            const auto byMastery = bonus->find("byMastery");
            if (byMastery == bonus->end() || !readTriple(*byMastery, skill.classPoints.byMastery)) {
                return makeError("three whole numbers are required: Basic, Expert, Master",
                                 where("classPoints.byMastery"));
            }
        }
        result.push_back(std::move(skill));
    }
    return result;
}

Result<ClassLineDef> readClass(const nlohmann::json& entry, const std::vector<SkillDef>& skills,
                               const std::string& at) {
    if (!entry.is_object()) {
        return makeError("an object is required", at);
    }
    ClassLineDef line;
    const auto key = entry.find("key");
    if (key == entry.end() || !isKey(*key)) {
        return makeError("a key is required", at + ".key");
    }
    line.key = key->get<std::string>();
    const auto tiers = entry.find("tiers");
    if (tiers == entry.end() || !tiers->is_array() || tiers->size() != line.tiers.size() ||
        !std::ranges::all_of(*tiers, isKey)) {
        return makeError("three keys are required", at + ".tiers");
    }
    for (std::size_t t = 0; t < line.tiers.size(); ++t) {
        line.tiers[t] = (*tiers)[t].get<std::string>();
    }
    for (const auto& [name, points] :
         {std::pair{"hitPoints", &line.hitPoints}, std::pair{"spellPoints", &line.spellPoints}}) {
        const auto value = entry.find(name);
        if (value == entry.end()) {
            return makeError("an object is required", std::format("{}.{}", at, name));
        }
        auto read = readPoints(*value, std::format("{}.{}", at, name));
        if (!read) {
            return read.error();
        }
        *points = read.value();
    }
    const auto spellStatistics = entry.find("spellPoints")->find("statistics");
    const auto statisticsAt = at + ".spellPoints.statistics";
    if (spellStatistics == entry.find("spellPoints")->end() || !spellStatistics->is_array()) {
        return makeError("an array of statistics is required", statisticsAt);
    }
    for (const auto& name : *spellStatistics) {
        const auto statistic = name.is_string() ? statisticOf(name.get<std::string>()) : std::nullopt;
        if (!statistic) {
            return makeError("a statistic is required (might .. luck)", statisticsAt);
        }
        line.spellStatistics.push_back(*statistic);
    }
    const auto start = entry.find("startStatistics");
    if (start == entry.end() || !start->is_object()) {
        return makeError("an object is required", at + ".startStatistics");
    }
    for (std::size_t s = 0; s < kStatistics; ++s) {
        const auto value = start->find(kStatisticKeys[s]);
        if (value == start->end() || !value->is_number_unsigned()) {
            return makeError("a whole number is required",
                             std::format("{}.startStatistics.{}", at, kStatisticKeys[s]));
        }
        line.startStatistics[s] = value->get<int>();
    }
    const auto access = entry.find("skills");
    if (access == entry.end() || !access->is_object()) {
        return makeError("an object is required", at + ".skills");
    }
    line.skills.assign(skills.size(), SkillAccess::None);
    for (const auto& [name, value] : access->items()) {
        const auto skill = std::ranges::find(skills, name, &SkillDef::key);
        const auto kind = value.is_string()
                              ? std::ranges::find(kAccessKeys, value.get<std::string>(),
                                                  &std::pair<std::string_view, SkillAccess>::first)
                              : kAccessKeys.end();
        if (skill == skills.end() || kind == kAccessKeys.end()) {
            return makeError("a skill with start, offered or learned is required",
                             std::format("{}.skills.{}", at, name));
        }
        line.skills[static_cast<std::size_t>(skill - skills.begin())] = kind->second;
    }
    return line;
}

Result<std::vector<StatisticStep>> readEffects(const nlohmann::json& root, std::string_view source) {
    const auto where = std::format("{}: statisticEffects", source);
    const auto effects = root.find("statisticEffects");
    if (effects == root.end() || !effects->is_array() || effects->empty()) {
        return makeError("an array of [from, effect] is required", where);
    }
    std::vector<StatisticStep> result;
    for (const auto& step : *effects) {
        if (!step.is_array() || step.size() != 2 || !step[0].is_number_unsigned() ||
            !step[1].is_number_integer()) {
            return makeError("an array of [from, effect] is required", where);
        }
        const auto from = step[0].get<int>();
        if (!result.empty() && from >= result.back().from) {
            return makeError("the steps go down", where);
        }
        result.push_back({.from = from, .effect = step[1].get<int>()});
    }
    if (result.back().from != 0) {
        return makeError("the last step is from 0", where);
    }
    return result;
}

int sumOfPoints(const PointsDef& points, int tier, int level, int effect) {
    return points.base + (points.perLevel.at(static_cast<std::size_t>(tier)) * (level + effect));
}

} // namespace

int CharacterRules::effectOf(int value) const noexcept {
    const auto step = std::ranges::find_if(effects, [&](const StatisticStep& s) { return value >= s.from; });
    if (step != effects.end()) {
        return step->effect;
    }
    return effects.empty() ? 0 : effects.back().effect;
}

const ClassLineDef* CharacterRules::findClass(std::string_view key) const noexcept {
    const auto found = std::ranges::find(classes, key, &ClassLineDef::key);
    return found == classes.end() ? nullptr : &*found;
}

int CharacterRules::skillIndex(std::string_view key) const noexcept {
    const auto found = std::ranges::find(skills, key, &SkillDef::key);
    return found == skills.end() ? -1 : static_cast<int>(found - skills.begin());
}

SkillAccess CharacterRules::access(const ClassLineDef& line, std::string_view skill) const noexcept {
    const auto index = skillIndex(skill);
    if (index < 0 || static_cast<std::size_t>(index) >= line.skills.size()) {
        return SkillAccess::None;
    }
    return line.skills[static_cast<std::size_t>(index)];
}

int CharacterRules::skillPoints(const PointsDef& points, ClassPointsBonus::Target target, int tier,
                                std::span<const SkillLevel> known) const {
    const auto perLevel = points.perLevel.at(static_cast<std::size_t>(tier));
    int sum = 0;
    for (std::size_t i = 0; i < known.size() && i < skills.size(); ++i) {
        const auto& bonus = skills[i].classPoints;
        if (bonus.target != target || known[i].mastery == Mastery::None) {
            continue;
        }
        const auto rank = static_cast<std::size_t>(known[i].mastery) - 1;
        sum += known[i].level * perLevel * bonus.byMastery.at(rank);
    }
    return sum;
}

int CharacterRules::hitPoints(const ClassLineDef& line, int tier, int level, const Statistics& statistics,
                              std::span<const SkillLevel> known) const {
    const auto endurance = statistics[static_cast<std::size_t>(Statistic::Endurance)];
    return sumOfPoints(line.hitPoints, tier, level, effectOf(endurance)) +
           skillPoints(line.hitPoints, ClassPointsBonus::Target::HitPoints, tier, known);
}

int CharacterRules::spellPoints(const ClassLineDef& line, int tier, int level, const Statistics& statistics,
                                std::span<const SkillLevel> known) const {
    int effect = 0;
    for (const auto statistic : line.spellStatistics) {
        effect += effectOf(statistics[static_cast<std::size_t>(statistic)]);
    }
    return sumOfPoints(line.spellPoints, tier, level, effect) +
           skillPoints(line.spellPoints, ClassPointsBonus::Target::SpellPoints, tier, known);
}

Result<CharacterRules> parseCharacterRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    CharacterRules rules;
    auto skills = readSkills(root, source);
    if (!skills) {
        return skills.error();
    }
    rules.skills = std::move(skills).value();
    const auto classes = root.find("classes");
    if (classes == root.end() || !classes->is_array()) {
        return makeError("an array is required", std::format("{}: classes", source));
    }
    for (std::size_t i = 0; i < classes->size(); ++i) {
        const auto at = std::format("{}: classes[{}]", source, i);
        auto line = readClass((*classes)[i], rules.skills, at);
        if (!line) {
            return line.error();
        }
        if (rules.findClass(line.value().key) != nullptr) {
            return makeError("the key is used twice", at + ".key");
        }
        rules.classes.push_back(std::move(line).value());
    }
    auto effects = readEffects(root, source);
    if (!effects) {
        return effects.error();
    }
    rules.effects = std::move(effects).value();
    return rules;
}

Result<CharacterRules> loadCharacterRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseCharacterRules(text.value(), file.generic_string());
}

} // namespace mm6r::rules
