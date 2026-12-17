#include "mm6r/rules/weather.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <format>
#include <string>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

constexpr int kHundred = 100;

int below(const Random& random, std::size_t count) {
    return random && count > 0 ? static_cast<int>(random(count)) : 0;
}

char lowered(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

} // namespace

std::string pickSky(const WeatherRules& rules, std::string_view first, std::string_view stored,
                    std::optional<std::uint64_t> leftDay, std::uint64_t today, int daysPerMonth,
                    const Random& random) {
    if (!leftDay) {
        return std::string(first);
    }
    const auto month = static_cast<std::uint64_t>(std::max(daysPerMonth, 1));
    if (*leftDay % month == today % month) {
        return stored.empty() ? std::string(first) : std::string(stored);
    }
    const bool rare = below(random, kHundred) < rules.rareChance;
    const auto& skies = rare ? rules.rareSkies : rules.usualSkies;
    if (skies.empty()) {
        return std::string(first);
    }
    const int number = skies.at(static_cast<std::size_t>(below(random, skies.size())));
    return std::format("{}{:0{}}", rules.skyName, number, rules.skyDigits);
}

std::optional<Fog> rollFog(const WeatherRules& rules, std::string_view file, const Random& random) {
    if (rules.chances.empty() || rules.chances.front().empty()) {
        return std::nullopt;
    }
    const auto place = [&file](std::size_t at, std::string_view of, std::size_t count) {
        const auto found = at < file.size() ? of.find(lowered(file[at])) : std::string_view::npos;
        return std::min(found != std::string_view::npos ? found : of.size(), count - 1);
    };
    const auto row = place(rules.nameAt + 1, rules.rows, rules.chances.size());
    const auto& line = rules.chances.at(row);
    const auto column = place(rules.nameAt, rules.columns, line.size());
    // The roll is made whether or not the map has a chance (the exe's).
    const int roll = below(random, kHundred);
    int sum = 0;
    const auto& chances = line.at(column);
    for (std::size_t kind = 0; kind < chances.size() && kind < rules.kinds.size(); ++kind) {
        sum += chances[kind];
        if (chances[kind] > 0 && roll < sum) {
            return Fog{.start = rules.kinds[kind].start, .end = rules.kinds[kind].end};
        }
    }
    return std::nullopt;
}

float fogShare(const WeatherRules& rules, const Fog& fog, float distance) noexcept {
    const auto all = static_cast<float>(std::max(rules.levelsAll, 1));
    const auto deepest = static_cast<float>(rules.levels);
    if (distance < static_cast<float>(fog.start)) {
        return 0.0f;
    }
    if (distance > static_cast<float>(fog.end) || fog.end <= fog.start) {
        return deepest / all;
    }
    const float part = (distance - static_cast<float>(fog.start)) / static_cast<float>(fog.end - fog.start);
    return std::min(deepest * part, deepest) / all;
}

bool fogSeen(const WeatherRules& rules, float hour) noexcept {
    return hour >= static_cast<float>(rules.seenFrom) && hour < static_cast<float>(rules.seenUntil);
}

Result<WeatherRules> parseWeatherRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto where = std::format("{}: weather", source);
    const auto entry = root.find("weather");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", where);
    }
    WeatherRules out;
    try {
        const auto& skies = entry->at("skies");
        out.skyName = skies.at("name").get<std::string>();
        out.skyDigits = skies.at("digits").get<int>();
        out.rareSkies = skies.at("rare").get<std::vector<int>>();
        out.rareChance = skies.at("rareChance").get<int>();
        out.usualSkies = skies.at("usual").get<std::vector<int>>();
        const auto& fog = entry->at("fog");
        out.nameAt = fog.at("nameAt").get<std::size_t>();
        out.columns = fog.at("columns").get<std::string>();
        out.rows = fog.at("rows").get<std::string>();
        out.chances = fog.at("chances").get<std::vector<std::vector<std::vector<int>>>>();
        for (const auto& kind : fog.at("kinds")) {
            out.kinds.push_back({.start = kind.at(0).get<int>(), .end = kind.at(1).get<int>()});
        }
        out.rollHour = fog.at("rollHour").get<int>();
        out.seenFrom = fog.at("seen").at(0).get<int>();
        out.seenUntil = fog.at("seen").at(1).get<int>();
        out.colour = fog.at("colour").get<std::array<int, 3>>();
        out.levels = fog.at("levels").at(0).get<int>();
        out.levelsAll = fog.at("levels").at(1).get<int>();
    } catch (const nlohmann::json::exception& error) {
        return makeError(error.what(), where);
    }
    const bool sized = std::ranges::all_of(out.chances, [&out](const auto& row) {
        return row.size() == out.columns.size() &&
               std::ranges::all_of(row, [&out](const auto& one) { return one.size() == out.kinds.size(); });
    });
    if (out.chances.size() != out.rows.size() + 1 || !sized || out.levelsAll <= 0 || out.skyDigits < 0) {
        return makeError("a row of chances for each row and one more, a column for each column (the last "
                         "also for any other letter), a chance for each kind",
                         where + ".fog");
    }
    return out;
}

} // namespace mm6r::rules
