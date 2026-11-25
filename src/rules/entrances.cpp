#include "mm6r/rules/entrances.h"

#include <nlohmann/json.hpp>

#include <format>
#include <string>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

std::string_view Entrances::iconOf(std::string_view named) const noexcept {
    const auto found = icons.find(named);
    return found != icons.end() ? std::string_view(found->second) : named;
}

Result<Entrances> parseEntrances(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    Entrances result;
    const auto entrances = root.find("entrances");
    if (entrances == root.end()) {
        return result;
    }
    if (!entrances->is_object()) {
        return makeError("an object is required", std::format("{}: entrances", source));
    }
    if (const auto icons = entrances->find("icons"); icons != entrances->end()) {
        if (!icons->is_object()) {
            return makeError("an object is required", std::format("{}: entrances.icons", source));
        }
        for (const auto& [named, icon] : icons->items()) {
            if (!icon.is_string()) {
                return makeError("a name is required", std::format("{}: entrances.icons.{}", source, named));
            }
            result.icons.emplace(named, icon.get<std::string>());
        }
    }
    if (const auto exit = entrances->find("exit"); exit != entrances->end()) {
        if (!exit->is_string()) {
            return makeError("a name is required", std::format("{}: entrances.exit", source));
        }
        result.exit = exit->get<std::string>();
    }
    return result;
}

Result<Entrances> loadEntrances(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseEntrances(text.value(), file.generic_string());
}

} // namespace mm6r::rules
