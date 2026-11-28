#include "mm6r/rules/quick_reference.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <utility>

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<QuickReferenceRules> parseQuickReference(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    QuickReferenceRules out;
    const auto entry = root.find("quickReference");
    if (entry == root.end()) {
        return out;
    }
    const auto where = std::format("{}: quickReference", source);
    if (!entry->is_object()) {
        return makeError("an object is required", where);
    }
    const auto colours = entry->find("conditionColours");
    if (colours == entry->end() || !colours->is_object()) {
        return makeError("conditionColours is required", where);
    }
    for (const auto& [name, field] :
         {std::pair{"mild", &out.mild}, std::pair{"serious", &out.serious}, std::pair{"grave", &out.grave}}) {
        const auto list = colours->find(name);
        if (list == colours->end() || !list->is_array() ||
            !std::ranges::all_of(*list, [](const nlohmann::json& c) { return c.is_number_unsigned(); })) {
            return makeError("an array of conditions is required", std::format("{}.{}", where, name));
        }
        *field = list->get<std::vector<std::size_t>>();
    }
    const auto good = entry->find("reputationGood");
    if (good == entry->end() || !good->is_number_integer()) {
        return makeError("reputationGood is required", where);
    }
    out.reputationGood = good->get<int>();
    const auto low = entry->find("cardLowPercent");
    if (low == entry->end() || !low->is_number_integer()) {
        return makeError("cardLowPercent is required", where);
    }
    out.cardLowPercent = low->get<int>();
    return out;
}

std::string conditionSeverity(const QuickReferenceRules& rules, std::size_t condition) {
    for (const auto& [name, list] : {std::pair{"mild", &rules.mild}, std::pair{"serious", &rules.serious},
                                     std::pair{"grave", &rules.grave}}) {
        if (std::ranges::find(*list, condition) != list->end()) {
            return name;
        }
    }
    return {};
}

std::string reputationState(const QuickReferenceRules& rules, int reputation) {
    if (reputation < 0) {
        return "bad";
    }
    return reputation >= rules.reputationGood ? "good" : "";
}

} // namespace mm6r::rules
