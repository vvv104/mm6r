#include "mm6r/rules/saves.h"

#include <nlohmann/json.hpp>

#include <format>
#include <utility>

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<SaveRules> parseSaveRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto saves = root.find("saves");
    if (saves == root.end() || !saves->is_object()) {
        return makeError("no saves object", std::format("{}: saves", source));
    }
    SaveRules result;
    for (const auto& [key, value] :
         {std::pair{"slots", &result.slots}, std::pair{"autosaveText", &result.autosaveText},
          std::pair{"emptyText", &result.emptyText}, std::pair{"neverText", &result.neverText}}) {
        const auto given = saves->find(key);
        if (given == saves->end() || !given->is_number_unsigned()) {
            return makeError("a whole number of 0 or more is required",
                             std::format("{}: saves.{}", source, key));
        }
        *value = given->get<int>();
    }
    for (const auto& [key, value] :
         {std::pair{"never", &result.never}, std::pair{"firstSky", &result.firstSky}}) {
        const auto given = saves->find(key);
        if (given == saves->end() || !given->is_string()) {
            return makeError("a name is required", std::format("{}: saves.{}", source, key));
        }
        *value = given->get<std::string>();
    }
    return result;
}

} // namespace mm6r::rules
