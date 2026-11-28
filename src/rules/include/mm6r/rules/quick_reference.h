#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// What the Quick Reference window colours (06): facts of the exe
// (ADR-0013), the `quickReference` object of a rules file such as
// rules/mm6.json. Conditions by their index in the order of saves.
struct QuickReferenceRules {
    // The main condition shows green when mild, yellow when serious, red
    // when grave.
    std::vector<std::size_t> mild;
    std::vector<std::size_t> serious;
    std::vector<std::size_t> grave;
    // The party's reputation (with its hirelings) shows red below 0, green
    // from `reputationGood` on.
    int reputationGood = 0;
    // A portrait's card (a right click held) shows the current hit and spell
    // points red while they are below this percent of the full ones.
    int cardLowPercent = 0;
};

[[nodiscard]] core::Result<QuickReferenceRules> parseQuickReference(std::string_view json,
                                                                    std::string_view source);

// The colour key of `condition` (rules::Character::conditions): "mild",
// "serious", "grave"; empty for one in none of them.
[[nodiscard]] std::string conditionSeverity(const QuickReferenceRules& rules, std::size_t condition);

// The colour key of the party's reputation: "bad" below 0, "good" from
// `reputationGood` on, else empty.
[[nodiscard]] std::string reputationState(const QuickReferenceRules& rules, int reputation);

} // namespace mm6r::rules
