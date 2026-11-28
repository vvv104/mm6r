#include "mm6r/rules/appraisal.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <format>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

// Whether the level of `skill` × its mastery's factor reaches `difficulty`.
bool skilled(const AppraisalRules& rules, int difficulty, SkillLevel skill) noexcept {
    if (skill.mastery == Mastery::None) {
        return false;
    }
    const auto factor = rules.byMastery.at(static_cast<std::size_t>(skill.mastery) - 1);
    return skill.level * factor >= difficulty;
}

bool professionsOf(const nlohmann::json& list, std::vector<std::uint32_t>& out) {
    if (!list.is_array()) {
        return false;
    }
    for (const auto& profession : list) {
        if (!profession.is_number_unsigned()) {
            return false;
        }
        out.push_back(profession.get<std::uint32_t>());
    }
    return true;
}

} // namespace

Result<AppraisalRules> parseAppraisalRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto at = std::format("{}: appraisal", source);
    const auto entry = root.find("appraisal");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", at);
    }
    AppraisalRules out;
    const auto factors = entry->find("byMastery");
    if (factors == entry->end() || !factors->is_array() || factors->size() != out.byMastery.size()) {
        return makeError("three whole numbers are required", at + ".byMastery");
    }
    for (std::size_t i = 0; i < out.byMastery.size(); ++i) {
        if (!(*factors)[i].is_number_integer()) {
            return makeError("three whole numbers are required", at + ".byMastery");
        }
        out.byMastery.at(i) = (*factors)[i].get<int>();
    }
    const auto identifiers = entry->find("identifiers");
    if (identifiers == entry->end() || !professionsOf(*identifiers, out.identifiers)) {
        return makeError("an array of professions is required", at + ".identifiers");
    }
    const auto repairers = entry->find("repairers");
    if (repairers == entry->end() || !repairers->is_array()) {
        return makeError("an array is required", at + ".repairers");
    }
    for (const auto& repairer : *repairers) {
        const auto profession = repairer.find("profession");
        const auto equip = repairer.find("equip");
        if (!repairer.is_object() || profession == repairer.end() || !profession->is_number_unsigned() ||
            equip == repairer.end() || !equip->is_array()) {
            return makeError("a profession and an array of equip stats are required", at + ".repairers");
        }
        AppraisalRules::Repairer one{.profession = profession->get<std::uint32_t>(), .equip = {}};
        for (const auto& stat : *equip) {
            if (!stat.is_string()) {
                return makeError("an array of equip stats is required", at + ".repairers");
            }
            one.equip.push_back(stat.get<std::string>());
        }
        out.repairers.push_back(std::move(one));
    }
    return out;
}

Result<AppraisalRules> loadAppraisalRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseAppraisalRules(text.value(), file.generic_string());
}

SkillLevel bestSkill(const AppraisalRules& rules, std::span<const SkillLevel> skills) noexcept {
    const auto worth = [&](SkillLevel skill) {
        if (skill.mastery == Mastery::None || skill.level <= 0) {
            return 0;
        }
        return skill.level * rules.byMastery.at(static_cast<std::size_t>(skill.mastery) - 1);
    };
    SkillLevel best{};
    for (const auto skill : skills) {
        if (worth(skill) > worth(best)) {
            best = skill;
        }
    }
    return best;
}

bool identifies(const AppraisalRules& rules, int difficulty, SkillLevel skill,
                std::span<const std::uint32_t> hired) noexcept {
    const bool hiredOne = std::ranges::any_of(hired, [&](std::uint32_t profession) {
        return std::ranges::find(rules.identifiers, profession) != rules.identifiers.end();
    });
    return hiredOne || skilled(rules, difficulty, skill);
}

bool repairs(const AppraisalRules& rules, int difficulty, std::string_view equipStat, SkillLevel skill,
             std::span<const std::uint32_t> hired) {
    const auto lower = [](std::string_view text) {
        std::string out(text);
        std::ranges::transform(out, out.begin(), [](char c) {
            return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        });
        return out;
    };
    const auto stat = lower(equipStat);
    for (const auto& repairer : rules.repairers) {
        if (std::ranges::find(hired, repairer.profession) != hired.end() &&
            std::ranges::any_of(repairer.equip, [&](const std::string& one) { return lower(one) == stat; })) {
            return true;
        }
    }
    return skilled(rules, difficulty, skill);
}

} // namespace mm6r::rules
