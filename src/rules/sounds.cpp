#include "mm6r/rules/sounds.h"

#include <nlohmann/json.hpp>

#include <format>
#include <string>
#include <utility>

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<SoundRules> parseSoundRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto where = std::format("{}: sounds", source);
    const auto entry = root.find("sounds");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", where);
    }
    SoundRules out;
    const auto hearing = entry->find("hearing");
    if (hearing == entry->end() || !hearing->is_number() || hearing->get<float>() <= 0.0f) {
        return makeError("a number above 0 is required", where + ".hearing");
    }
    out.hearing = hearing->get<float>();
    const auto monsters = entry->find("monsters");
    if (monsters == entry->end() || !monsters->is_object()) {
        return makeError("an object is required", where + ".monsters");
    }
    for (const auto& [name, field] :
         {std::pair{"pursuing", &out.pursuing}, std::pair{"fidgeting", &out.fidgeting},
          std::pair{"standing", &out.standing}}) {
        const auto value = monsters->find(name);
        if (value == monsters->end() || !value->is_number_integer() || value->get<int>() < 0 ||
            value->get<int>() > 100) {
            return makeError("a whole number from 0 to 100 is required",
                             std::format("{}.monsters.{}", where, name));
        }
        *field = value->get<int>();
    }
    return out;
}

} // namespace mm6r::rules
