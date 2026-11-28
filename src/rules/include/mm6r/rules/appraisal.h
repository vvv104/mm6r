#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/classes.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// What a character makes of an item looked at (08): facts of the exe
// (ADR-0013), the `appraisal` object of a rules file such as rules/mm6.json.
// The selected character identifies an item, or repairs a broken one, when
// a hireling of a profession that does it is in the party, or when the
// level of their skill × `byMastery` of its mastery (Basic, Expert, Master)
// reaches the item's difficulty (ITEMS.TXT); a hireling repairs the kinds of
// items (their equip stat) of their profession.
struct AppraisalRules {
    std::array<int, 3> byMastery{};
    std::vector<std::uint32_t> identifiers; // professions
    struct Repairer {
        std::uint32_t profession = 0;
        std::vector<std::string> equip;
    };
    std::vector<Repairer> repairers;
};

[[nodiscard]] core::Result<AppraisalRules> parseAppraisalRules(std::string_view json,
                                                               std::string_view source);
[[nodiscard]] core::Result<AppraisalRules> loadAppraisalRules(const std::filesystem::path& file);

// The best of `skills` (a skill's level × its mastery's factor): who of the
// party identifies or repairs for the rest; none if `skills` is empty.
[[nodiscard]] SkillLevel bestSkill(const AppraisalRules& rules, std::span<const SkillLevel> skills) noexcept;

// Whether one of Identify Item `skill`, with the hirelings of `hired`
// professions, identifies an item of `difficulty`.
[[nodiscard]] bool identifies(const AppraisalRules& rules, int difficulty, SkillLevel skill,
                              std::span<const std::uint32_t> hired) noexcept;

// Whether one of Repair Item `skill`, with the hirelings of `hired`
// professions, repairs an item of `difficulty` and `equipStat`.
[[nodiscard]] bool repairs(const AppraisalRules& rules, int difficulty, std::string_view equipStat,
                           SkillLevel skill, std::span<const std::uint32_t> hired);

} // namespace mm6r::rules
