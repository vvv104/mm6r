#include "mm6r/rules/turns.h"

#include <nlohmann/json.hpp>

#include <format>
#include <string>
#include <tuple>

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<TurnRules> parseTurnRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto where = std::format("{}: turns", source);
    const auto entry = root.find("turns");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", where);
    }
    TurnRules out;
    for (const auto& [name, field, least] :
         {std::tuple{"round", &out.round, 1}, std::tuple{"leastTurn", &out.leastTurn, 0},
          std::tuple{"lateCharacter", &out.lateCharacter, 0}, std::tuple{"moveStep", &out.moveStep, 0},
          std::tuple{"idle", &out.idle, 0}, std::tuple{"rest", &out.rest, 0},
          std::tuple{"restSpread", &out.restSpread, 1}}) {
        const auto value = entry->find(name);
        if (value == entry->end() || !value->is_number_integer() || value->get<int>() < least) {
            return makeError(std::format("a whole number from {} is required", least),
                             std::format("{}.{}", where, name));
        }
        *field = value->get<int>();
    }
    const auto starts = entry->find("characterStarts");
    if (starts == entry->end() || !starts->is_array() || starts->empty()) {
        return makeError("a list of whole numbers is required", std::format("{}.characterStarts", where));
    }
    for (const auto& number : *starts) {
        if (!number.is_number_integer()) {
            return makeError("a list of whole numbers is required", std::format("{}.characterStarts", where));
        }
        out.characterStarts.push_back(number.get<int>());
    }
    for (const auto& [name, field] :
         {std::tuple{"ticksPerUnit", &out.ticksPerUnit}, std::tuple{"roundClock", &out.roundClock},
          std::tuple{"monsterPace", &out.monsterPace}}) {
        const auto value = entry->find(name);
        if (value == entry->end() || !value->is_number() || value->get<float>() <= 0.0f) {
            return makeError("a number above 0 is required", std::format("{}.{}", where, name));
        }
        *field = value->get<float>();
    }
    return out;
}

} // namespace mm6r::rules
