#include "mm6r/rules/monster_acts.h"

#include <nlohmann/json.hpp>

#include <format>
#include <string>
#include <type_traits>

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<MonsterActRules> parseMonsterActs(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    MonsterActRules out;
    const auto entry = root.find("monsterActs");
    if (entry == root.end()) {
        return out;
    }
    const auto number = [&](const char* key, auto& into) {
        const auto found = entry->find(key);
        if (found == entry->end() || !found->is_number_unsigned()) {
            return false;
        }
        into = found->get<std::remove_reference_t<decltype(into)>>();
        return true;
    };
    if (!entry->is_object() || !number("stand", out.stand) || !number("fidgetPercent", out.fidgetPercent) ||
        !number("walkOffset", out.walkOffset) || out.fidgetPercent > 100) {
        return makeError("stand, fidgetPercent (at most 100) and walkOffset are required",
                         std::format("{}: monsterActs", source));
    }
    return out;
}

} // namespace mm6r::rules
