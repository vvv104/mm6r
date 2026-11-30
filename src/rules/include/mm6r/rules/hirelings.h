#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"

#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// Hirelings (08): facts of the exe (ADR-0013), the `hirelings` object of a
// rules file such as rules/mm6.json. One is hired for the join cost of their
// profession (npcprof.txt), but those of `freeProfessions` for nothing; each
// takes the join cost / `sharePerCost` percent (at least 1) of the gold the
// party finds.
struct HirelingRules {
    std::vector<std::uint32_t> freeProfessions;
    int sharePerCost = 0;
    // Hirelings of these professions add this percent to the gold found.
    std::map<std::uint32_t, int> goldBonus;
    // What hirelings of these professions add to every character.
    std::map<std::uint32_t, PartyBonuses> partyBonuses;
};

[[nodiscard]] core::Result<HirelingRules> parseHirelingRules(std::string_view json, std::string_view source);
[[nodiscard]] core::Result<HirelingRules> loadHirelingRules(const std::filesystem::path& file);

// What hiring one of `profession` with `joinCost` costs.
[[nodiscard]] int hirePrice(const HirelingRules& rules, std::uint32_t profession, int joinCost) noexcept;

// The percent of found gold one of `joinCost` takes (%17 of their words).
[[nodiscard]] int goldPercent(const HirelingRules& rules, int joinCost) noexcept;

// What of `gold` found the hirelings of `joinCosts` take: the sum of their
// join costs / `sharePerCost` percent of it, at least 1 when any takes some.
[[nodiscard]] std::int64_t goldShare(const HirelingRules& rules, std::span<const int> joinCosts,
                                     std::int64_t gold) noexcept;

// What the hirelings of `professions` add to every character, together.
[[nodiscard]] PartyBonuses partyBonuses(const HirelingRules& rules,
                                        std::span<const std::uint32_t> professions) noexcept;

// The gold found with what the hirelings of `professions` add to it (read
// from the exe), before their share.
[[nodiscard]] std::int64_t foundGold(const HirelingRules& rules, std::span<const std::uint32_t> professions,
                                     std::int64_t gold) noexcept;

// A hireling's words with their fields filled: %01 the name, %17 the
// percent of gold taken.
[[nodiscard]] std::string hirelingWords(std::string_view words, std::string_view name, int percent);

} // namespace mm6r::rules
