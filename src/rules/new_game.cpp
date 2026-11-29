#include "mm6r/rules/new_game.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

constexpr float kHoursPerDay = 24.0f;

bool mapFile(std::string_view name) {
    const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
    const auto endsWith = [&](std::string_view ending) {
        return name.size() > ending.size() &&
               std::ranges::equal(name.substr(name.size() - ending.size()), ending, {}, lower);
    };
    return endsWith(".odm") || endsWith(".blv");
}

} // namespace

Result<NewGame> parseNewGame(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto start = root.find("newGame");
    if (start == root.end() || !start->is_object()) {
        return makeError("no newGame object", std::format("{}: newGame", source));
    }
    NewGame result;
    const auto map = start->find("map");
    if (map == start->end() || !map->is_string() || !mapFile(map->get<std::string>())) {
        return makeError("a *.odm or *.blv file name is required", std::format("{}: newGame.map", source));
    }
    result.map = map->get<std::string>();
    const auto hour = start->find("hour");
    if (hour == start->end() || !hour->is_number() || hour->get<double>() < 0.0 ||
        hour->get<double>() >= kHoursPerDay) {
        return makeError("an hour from 0 up to 24 is required", std::format("{}: newGame.hour", source));
    }
    result.hour = hour->get<float>();
    for (const auto& [key, value] : {std::pair{"gold", &result.gold}, std::pair{"food", &result.food}}) {
        const auto given = start->find(key);
        if (given == start->end()) {
            continue;
        }
        if (!given->is_number_unsigned()) {
            return makeError("a whole number of 0 or more is required",
                             std::format("{}: newGame.{}", source, key));
        }
        *value = given->get<int>();
    }
    return result;
}

Result<NewGame> loadNewGame(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseNewGame(text.value(), file.generic_string());
}

} // namespace mm6r::rules
