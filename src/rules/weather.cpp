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
#include <utility>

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

std::vector<int> fogChances(const WeatherRules& rules, std::string_view file) {
    if (rules.chances.empty() || rules.chances.front().empty()) {
        return {};
    }
    const auto place = [&file](std::size_t at, std::string_view of, std::size_t count) {
        const auto found = at < file.size() ? of.find(lowered(file[at])) : std::string_view::npos;
        return std::min(found != std::string_view::npos ? found : of.size(), count - 1);
    };
    const auto row = place(rules.nameAt + 1, rules.rows, rules.chances.size());
    const auto& line = rules.chances.at(row);
    return line.at(place(rules.nameAt, rules.columns, line.size()));
}

std::optional<Fog> fogAt(const WeatherRules& rules, float thickness) {
    if (rules.steps.empty() || thickness < rules.steps.front().thickness || thickness <= 0.0f) {
        return std::nullopt;
    }
    const auto& last = rules.steps.back();
    float start = last.start;
    float end = last.end;
    for (std::size_t i = 0; i + 1 < rules.steps.size(); ++i) {
        const auto& from = rules.steps[i];
        const auto& to = rules.steps[i + 1];
        if (thickness <= to.thickness) {
            const float t = to.thickness > from.thickness
                                ? (thickness - from.thickness) / (to.thickness - from.thickness)
                                : 1.0f;
            start = from.start + ((to.start - from.start) * t);
            end = from.end + ((to.end - from.end) * t);
            break;
        }
    }
    return Fog{.start = static_cast<int>(std::lround(start)), .end = static_cast<int>(std::lround(end))};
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
    double wind = 0.0;     // its direction, of a turn
    double hard = 0.0;     // how hard it rains
    double strength = 0.0; // how strongly the wind blows
    double dayFog = 0.0;
};

// The draws in force at change `index`. Each change keeps the last
// `keep` times in 100: the draws are those of the last change that drew.
Draws drawsAt(const WeatherRules& rules, std::uint64_t key, std::int64_t index) {
    constexpr int kMostKept = 64;
    constexpr double kWhole = 4294967296.0;
    Draws draws;
    for (int back = 0; back < kMostKept; ++back) {
        core::Random random(key, static_cast<std::uint64_t>(index - back));
        const bool kept = std::cmp_less(random.below(kHundred), rules.keep);
        draws.sky = static_cast<double>(random.next()) / kWhole;
        draws.rain = static_cast<double>(random.next()) / kWhole;
        draws.wind = static_cast<double>(random.next()) / kWhole;
        draws.hard = static_cast<double>(random.next()) / kWhole;
        draws.strength = static_cast<double>(random.next()) / kWhole;
        draws.dayFog = static_cast<double>(random.next()) / kWhole;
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
        const auto hard = static_cast<float>(draws.hard * draws.hard);
        out.rain += rains ? share * (rules.drizzle + ((1.0f - rules.drizzle) * hard)) : 0.0f;
        // A day's fog under the rainy sky (its chance as the climate's of a
        // night, the map's weighed in by the caller).
        const bool fogs = state + 1 == rules.skyStates.size() &&
                          draws.dayFog * kHundred < static_cast<double>(climate.fog) * rules.dayShare;
        out.fog += fogs ? share : 0.0f;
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
    // Mostly light, now and then strong, stronger under clouds.
    out.windStrength = static_cast<float>(draws.strength * draws.strength);
    out.cover /= total;
    out.cloudSize /= total;
    out.rain /= total;
    out.fog /= total;
    out.windStrength = std::min(1.0f, out.windStrength + (0.3f * out.cover));
    return out;
}

// The climates' chance in 100 of a night's fog, by their shares.
float climateFog(const WeatherRules& rules, std::span<const float> climates) {
    float total = 0.0f;
    float fog = 0.0f;
    for (std::size_t i = 0; i < rules.climates.size(); ++i) {
        const float share = i < climates.size() ? climates[i] : 0.0f;
        if (share > 0.0f) {
            fog += share * static_cast<float>(rules.climates[i].fog);
            total += share;
        }
    }
    if (total <= 0.0f) {
        return rules.climates.empty() ? 0.0f : static_cast<float>(rules.climates.front().fog);
    }
    return fog / total;
}

float smoothStep(double t) {
    const auto c = static_cast<float>(std::clamp(t, 0.0, 1.0));
    return c * c * (3.0f - (2.0f * c));
}

// The weather but the fog.
WeatherNow skyAt(const WeatherRules& rules, std::span<const float> climates, std::uint64_t key, double hours);

} // namespace

namespace {

WeatherNow skyAt(const WeatherRules& rules, std::span<const float> climates, std::uint64_t key,
                 double hours) {
    const double step = hours / rules.changeHours;
    const auto index = static_cast<std::int64_t>(std::floor(step));
    const auto from = weatherOf(rules, climates, drawsAt(rules, key, index));
    const auto to = weatherOf(rules, climates, drawsAt(rules, key, index + 1));
    const auto t = static_cast<float>(step - std::floor(step));
    const float smooth = t * t * (3.0f - (2.0f * t));
    const auto mix = [smooth](float a, float b) { return a + ((b - a) * smooth); };
    const float cover = mix(from.cover, to.cover);
    // It rains only from a sky as overcast as the rainy state's, the less the
    // clearer: no drops from a clear sky by a rainy climate's edge.
    float overcast = 1.0f;
    if (rules.skyStates.size() >= 2) {
        const float rainy = rules.skyStates.back().cover;
        const float below = rules.skyStates[rules.skyStates.size() - 2].cover;
        overcast = rainy > below ? std::clamp((cover - below) / (rainy - below), 0.0f, 1.0f) : 1.0f;
    }
    // By day the fog lies only under the rainy sky.
    float rainy = 1.0f;
    if (rules.skyStates.size() >= 2) {
        const float top = rules.skyStates.back().cover;
        const float before = rules.skyStates[rules.skyStates.size() - 2].cover;
        rainy = top > before ? std::clamp((cover - before) / (top - before), 0.0f, 1.0f) : 1.0f;
        rainy *= rainy;
    }
    return {.cover = cover,
            .cloudSize = mix(from.cloudSize, to.cloudSize),
            .rain = mix(from.rain, to.rain) * overcast,
            .wind = from.wind + ((to.wind - from.wind) * smooth),
            .windStrength = mix(from.windStrength, to.windStrength),
            .fog = mix(from.fog, to.fog) * rainy};
}

// The weight of each kind of the map's fog and its chance all told, of 100.
struct MapFog {
    std::vector<int> kinds;
    int all = 0;
};

// How thick a night's fog is at `hours`: the night of the evening before
// `hours` (or of this evening) as WeatherRules says.
float nightFog(const WeatherRules& rules, std::span<const float> climates, std::uint64_t key,
               const MapFog& map, double hours) {
    constexpr double kDay = 24.0;
    constexpr double kNoon = 12.0;
    constexpr std::uint64_t kNights = 0x6e696768745f666fULL;
    if (map.all <= 0 || rules.steps.empty()) {
        return 0.0f;
    }
    const auto night = static_cast<std::int64_t>(std::floor((hours - kNoon) / kDay));
    const double evening = static_cast<double>(night) * kDay; // its midnight before
    core::Random random(key ^ kNights, static_cast<std::uint64_t>(night));
    constexpr double kWhole = 4294967296.0;
    const auto draw = [&random] { return static_cast<double>(random.next()) / kWhole; };
    const double chance = draw();
    const double forms = evening + rules.forms[0] + ((rules.forms[1] - rules.forms[0]) * draw());
    const double lifts = evening + kDay + rules.lifts[0] + ((rules.lifts[1] - rules.lifts[0]) * draw());
    const double kindDraw = draw();
    if (hours < forms || hours > lifts + rules.ramp) {
        return 0.0f;
    }
    // Its chance: the climate's, the map's, the sky's as it forms, the rain
    // before.
    float odds = climateFog(rules, climates) / static_cast<float>(kHundred);
    odds *= static_cast<float>(map.all) / rules.fogNorm;
    if (skyAt(rules, climates, key, forms).cover > rules.clearBelow) {
        odds *= rules.cloudy;
    }
    bool rained = false;
    for (double back = 0.0; back <= rules.rainedHours && !rained; back += rules.changeHours / 2.0) {
        rained = skyAt(rules, climates, key, forms - back).rain > 0.0f;
    }
    if (rained) {
        odds *= rules.afterRain;
    }
    if (chance >= static_cast<double>(odds)) {
        return 0.0f;
    }
    // Its kind by the map's weights, the thickness of the step after none.
    int sum = 0;
    std::size_t kind = 0;
    for (; kind + 1 < map.kinds.size(); ++kind) {
        sum += map.kinds[kind];
        if (kindDraw * map.all < sum) {
            break;
        }
    }
    const auto step = std::min(kind + 1, rules.steps.size() - 1);
    const float thickness = rules.steps[step].thickness;
    return thickness * smoothStep((hours - forms) / rules.ramp) *
           (1.0f - smoothStep((hours - lifts) / rules.ramp));
}

} // namespace

WeatherNow weatherAt(const WeatherRules& rules, std::span<const float> climates, std::uint64_t seed,
                     std::string_view file, double hours) {
    const std::uint64_t key = seed ^ nameHash(file);
    auto now = skyAt(rules, climates, key, hours);
    MapFog map{.kinds = fogChances(rules, file), .all = 0};
    for (const int chance : map.kinds) {
        map.all += chance;
    }
    // The day's fog by the map's chances, at most the rules' thickness.
    const float dayOdds = std::min(1.0f, static_cast<float>(map.all) / rules.fogNorm);
    float fog = std::max(now.fog * dayOdds * rules.dayThickness, nightFog(rules, climates, key, map, hours));
    // The wind blows it away, a downpour thins it.
    if (rules.windGone > rules.calmBelow) {
        fog *= 1.0f - std::clamp((now.windStrength - rules.calmBelow) / (rules.windGone - rules.calmBelow),
                                 0.0f, 1.0f);
    }
    fog *= 1.0f - (rules.rainThins * now.rain * now.rain);
    now.fog = fog;
    return now;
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
                                    .rain = climate.at("rain").get<int>(),
                                    .fog = climate.at("fog").get<int>()});
        }
        out.changeHours = own.at("changeHours").get<double>();
        out.keep = own.at("keep").get<int>();
        out.climateReach = own.at("climateReach").get<float>();
        out.drizzle = own.at("drizzle").get<float>();
        const auto& ownFog = own.at("fog");
        for (const auto& step : ownFog.at("steps")) {
            out.steps.push_back({.thickness = step.at(0).get<float>(),
                                 .start = step.at(1).get<float>(),
                                 .end = step.at(2).get<float>()});
        }
        out.forms = ownFog.at("forms").get<std::array<double, 2>>();
        out.lifts = ownFog.at("lifts").get<std::array<double, 2>>();
        out.ramp = ownFog.at("ramp").get<double>();
        out.fogNorm = ownFog.at("norm").get<float>();
        out.clearBelow = ownFog.at("clearBelow").get<float>();
        out.cloudy = ownFog.at("cloudy").get<float>();
        out.afterRain = ownFog.at("afterRain").get<float>();
        out.rainedHours = ownFog.at("rainedHours").get<double>();
        out.dayShare = ownFog.at("dayShare").get<float>();
        out.dayThickness = ownFog.at("dayThickness").get<float>();
        out.calmBelow = ownFog.at("calmBelow").get<float>();
        out.windGone = ownFog.at("windGone").get<float>();
        out.rainThins = ownFog.at("rainThins").get<float>();
    } catch (const nlohmann::json::exception& error) {
        return makeError(error.what(), where);
    }
    const bool sized = std::ranges::all_of(out.chances, [&out](const auto& row) {
        return row.size() == out.columns.size() &&
               std::ranges::all_of(row, [&out](const auto& one) { return one.size() == out.kinds.size(); });
    });
    const bool climatesSized = std::ranges::all_of(
        out.climates, [&out](const auto& climate) { return climate.chances.size() == out.skyStates.size(); });
    const bool stepsRising = std::ranges::is_sorted(out.steps, {}, &WeatherRules::FogStep::thickness);
    if (out.skyStates.empty() || !climatesSized || out.changeHours <= 0.0 || out.keep < 0 ||
        out.keep >= kHundred || out.steps.empty() || !stepsRising || out.ramp <= 0.0 || out.fogNorm <= 0.0f) {
        return makeError(
            "a chance of each sky state for each climate, hours of a change above 0, a share kept "
            "below 100, the fog's steps rising, its ramp and norm above 0",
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
