#include "mm6r/rules/weather.h"

#include "mm6r/core/random.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <format>
#include <numbers>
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

std::optional<std::size_t> climateOf(const WeatherRules& rules, int tileSet) {
    for (std::size_t i = 0; i < rules.climates.size(); ++i) {
        if (std::ranges::find(rules.climates[i].tileSets, tileSet) != rules.climates[i].tileSets.end()) {
            return i;
        }
    }
    return std::nullopt;
}

namespace {

// FNV-1a of the name in lower case: the same on every platform.
std::uint64_t nameHash(std::string_view file) {
    constexpr std::uint64_t kBasis = 14695981039346656037ULL;
    constexpr std::uint64_t kPrime = 1099511628211ULL;
    std::uint64_t hash = kBasis;
    for (const char c : file) {
        hash = (hash ^ static_cast<std::uint8_t>(lowered(c))) * kPrime;
    }
    return hash;
}

// The draws of the weather in force at change `index`, each in [0, 1).
struct Draws {
    double sky = 0.0;
    double rain = 0.0;
    double wind = 0.0; // its direction, of a turn
};

// The draws in force at change `index`. Each change keeps the last
// `keep` times in 100: the draws are those of the last change that drew.
Draws drawsAt(const WeatherRules& rules, std::uint64_t key, std::int64_t index) {
    constexpr int kMostKept = 64;
    constexpr double kWhole = 4294967296.0;
    Draws draws;
    for (int back = 0; back < kMostKept; ++back) {
        core::Random random(key, static_cast<std::uint64_t>(index - back));
        const bool kept = static_cast<int>(random.below(kHundred)) < rules.keep;
        draws.sky = static_cast<double>(random.next()) / kWhole;
        draws.rain = static_cast<double>(random.next()) / kWhole;
        draws.wind = static_cast<double>(random.next()) / kWhole;
        if (!kept) {
            break;
        }
    }
    return draws;
}

WeatherNow weatherOf(const WeatherRules& rules, std::span<const float> climates, const Draws& draws) {
    WeatherNow out;
    float total = 0.0f;
    for (std::size_t i = 0; i < rules.climates.size(); ++i) {
        const float share = i < climates.size() ? climates[i] : 0.0f;
        if (share <= 0.0f) {
            continue;
        }
        const auto& climate = rules.climates[i];
        int sum = 0;
        std::size_t state = 0;
        for (; state + 1 < climate.chances.size(); ++state) {
            sum += climate.chances[state];
            if (draws.sky * kHundred < sum) {
                break;
            }
        }
        const auto& sky = rules.skyStates.at(state);
        const bool rains = state + 1 == rules.skyStates.size() && draws.rain * kHundred < climate.rain;
        out.cover += share * sky.cover;
        out.cloudSize += share * sky.cloudSize;
        out.rain += rains ? share : 0.0f;
        total += share;
    }
    if (total <= 0.0f) {
        if (rules.climates.empty()) {
            return out;
        }
        const std::array<float, 1> first{1.0f};
        return weatherOf(rules, first, draws);
    }
    const double turn = 2.0 * std::numbers::pi * draws.wind;
    out.wind = Vec2(static_cast<float>(std::cos(turn)), static_cast<float>(std::sin(turn)));
    out.cover /= total;
    out.cloudSize /= total;
    out.rain /= total;
    return out;
}

} // namespace

WeatherNow weatherAt(const WeatherRules& rules, std::span<const float> climates, std::uint64_t seed,
                     std::string_view file, double hours) {
    const std::uint64_t key = seed ^ nameHash(file);
    const double step = hours / rules.changeHours;
    const auto index = static_cast<std::int64_t>(std::floor(step));
    const auto from = weatherOf(rules, climates, drawsAt(rules, key, index));
    const auto to = weatherOf(rules, climates, drawsAt(rules, key, index + 1));
    const auto t = static_cast<float>(step - std::floor(step));
    const float smooth = t * t * (3.0f - (2.0f * t));
    const auto mix = [smooth](float a, float b) { return a + ((b - a) * smooth); };
    return {.cover = mix(from.cover, to.cover),
            .cloudSize = mix(from.cloudSize, to.cloudSize),
            .rain = mix(from.rain, to.rain),
            .wind = from.wind + ((to.wind - from.wind) * smooth)};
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
        const auto& own = entry->at("own");
        for (const auto& state : own.at("skyStates")) {
            out.skyStates.push_back(
                {.cover = state.at(0).get<float>(), .cloudSize = state.at(1).get<float>()});
        }
        for (const auto& climate : own.at("climates")) {
            out.climates.push_back({.name = climate.at("name").get<std::string>(),
                                    .tileSets = climate.at("tileSets").get<std::vector<int>>(),
                                    .chances = climate.at("sky").get<std::vector<int>>(),
                                    .rain = climate.at("rain").get<int>()});
        }
        out.changeHours = own.at("changeHours").get<double>();
        out.keep = own.at("keep").get<int>();
        out.climateReach = own.at("climateReach").get<float>();
    } catch (const nlohmann::json::exception& error) {
        return makeError(error.what(), where);
    }
    const bool sized = std::ranges::all_of(out.chances, [&out](const auto& row) {
        return row.size() == out.columns.size() &&
               std::ranges::all_of(row, [&out](const auto& one) { return one.size() == out.kinds.size(); });
    });
    const bool climatesSized = std::ranges::all_of(
        out.climates, [&out](const auto& climate) { return climate.chances.size() == out.skyStates.size(); });
    if (out.skyStates.empty() || !climatesSized || out.changeHours <= 0.0 || out.keep < 0 ||
        out.keep >= kHundred) {
        return makeError(
            "a chance of each sky state for each climate, hours of a change above 0, a share kept "
            "below 100",
            where + ".own");
    }
    if (out.chances.size() != out.rows.size() + 1 || !sized || out.levelsAll <= 0 || out.skyDigits < 0) {
        return makeError("a row of chances for each row and one more, a column for each column (the last "
                         "also for any other letter), a chance for each kind",
                         where + ".fog");
    }
    return out;
}

} // namespace mm6r::rules
