#include "mm6r/rules/weather.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <ostream>
#include <sstream>
#include <string>
#include <vector>

using mm6r::rules::Fog;
using mm6r::rules::WeatherRules;

namespace {

WeatherRules mm6Weather() {
    std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    std::stringstream text;
    text << file.rdbuf();
    return mm6r::rules::parseWeatherRules(text.str(), "mm6.json").value();
}

// A random source giving `values` in turn (each below the count asked).
mm6r::rules::Random rolling(std::vector<std::size_t> values) {
    auto at = std::make_shared<std::size_t>(0);
    return [values = std::move(values), at](std::size_t count) {
        const auto value = values.at(*at % values.size());
        ++*at;
        return value % count;
    };
}

} // namespace

TEST_CASE(
    "weather: the sky of the first visit, kept the same day of the month, else drawn anew, as the exe") {
    const auto rules = mm6Weather();
    // First visit.
    CHECK(pickSky(rules, "sky01", "", std::nullopt, 40, 28, rolling({0})) == "sky01");
    // Come back on the same day of the month, even 28 days later.
    CHECK(pickSky(rules, "sky01", "sky07", 12, 12, 28, rolling({0})) == "sky07");
    CHECK(pickSky(rules, "sky01", "sky07", 12, 40, 28, rolling({0})) == "sky07");
    CHECK(pickSky(rules, "sky01", "", 12, 12, 28, rolling({0})) == "sky01");
    // Another day: 19 of 100 a rare one, 20 a usual one.
    CHECK(pickSky(rules, "sky01", "sky07", 12, 13, 28, rolling({19, 2})) == "sky10");
    CHECK(pickSky(rules, "sky01", "sky07", 12, 13, 28, rolling({20, 8})) == "sky15");
}

TEST_CASE("weather: a map's chances of fog by the letters of its name, as the exe") {
    const auto rules = mm6Weather();
    // New Sorpigal (e3): 10, 5, 0 of 100.
    CHECK(fogChances(rules, "oute3.odm") == std::vector{10, 5, 0});
    // The Mire of the Damned (c3): 20, 30, 50.
    CHECK(fogChances(rules, "OUTC3.ODM") == std::vector{20, 30, 50});
    CHECK(fogChances(rules, "outb1.odm") == std::vector{30, 20, 10});
    // Another name: the last column and the third row (e3).
    CHECK(fogChances(rules, "zarena") == std::vector{10, 5, 0});
}

TEST_CASE(
    "weather: the fog covers by its distance to the deepest level, as the exe; where by its thickness") {
    const auto rules = mm6Weather();
    const Fog fog{.start = 4096, .end = 8192};
    CHECK(fogShare(rules, fog, 1000.0f) == doctest::Approx(0.0f));
    CHECK(fogShare(rules, fog, 6144.0f) == doctest::Approx(13.5f / 31.0f));
    CHECK(fogShare(rules, fog, 9000.0f) == doctest::Approx(27.0f / 31.0f));
    CHECK(rules.colour == std::array{128, 128, 128});
    CHECK_FALSE(mm6r::rules::parseWeatherRules(R"({"weather": {}})", "bad.json").ok());
    // The thickest as the exe's thickest, a third as its thinnest; between,
    // between; none at all below the first step.
    CHECK_FALSE(fogAt(rules, 0.0f).has_value());
    CHECK_FALSE(fogAt(rules, 0.01f).has_value());
    CHECK(fogAt(rules, 1.0f) == Fog{.start = 0, .end = 2048});
    CHECK(fogAt(rules, 0.67f) == Fog{.start = 0, .end = 4096});
    CHECK(fogAt(rules, 0.33f) == Fog{.start = 4096, .end = 8192});
    const auto half = fogAt(rules, 0.5f).value();
    CHECK(half.start > 0);
    CHECK(half.start < 4096);
    CHECK(half.end > 4096);
    CHECK(half.end < 8192);
}

TEST_CASE("weather: the fog lies by night and morning, by day only under the rainy sky, not in wind") {
    const auto rules = mm6Weather();
    std::vector<float> swamp(rules.climates.size(), 0.0f);
    swamp[mm6r::rules::climateOf(rules, 7).value()] = 1.0f;
    std::vector<float> temperate(rules.climates.size(), 0.0f);
    temperate[mm6r::rules::climateOf(rules, 0).value()] = 1.0f;
    const float rainy = rules.skyStates[rules.skyStates.size() - 2].cover;
    int mornings = 0;
    int afternoons = 0;
    int nights = 0;
    int sorpigal = 0;
    constexpr int kDays = 2000;
    for (int day = 0; day < kDays; ++day) {
        for (int hour = 0; hour < 24; ++hour) {
            const double hours = (day * 24.0) + hour + 0.5;
            const auto now = weatherAt(rules, swamp, 5, "outc3.odm", hours);
            CHECK(now.fog >= 0.0f);
            CHECK(now.fog <= 1.0f);
            // In the afternoon only under the rainy sky.
            if (hour >= 13 && hour <= 17) {
                if (now.cover <= rainy) {
                    CHECK(now.fog == 0.0f);
                }
                afternoons += now.fog > 0.05f ? 1 : 0;
            }
            // The wind blows it away; a downpour thins it.
            if (now.windStrength >= rules.windGone) {
                CHECK(now.fog == 0.0f);
            }
            CHECK(now.fog <= 1.0f - (rules.rainThins * now.rain * now.rain) + 0.0001f);
            if (hour == 6) {
                mornings += now.fog > 0.05f ? 1 : 0;
                sorpigal += weatherAt(rules, temperate, 5, "oute3.odm", hours).fog > 0.05f ? 1 : 0;
            }
            if (hour == 1) {
                nights += now.fog > 0.05f ? 1 : 0;
            }
        }
    }
    // The mire's mornings are often foggy, its nights too, its afternoons
    // seldom; New Sorpigal's mornings seldom.
    CHECK(mornings > kDays / 5);
    CHECK(nights > kDays / 8);
    CHECK(afternoons < mornings);
    CHECK(sorpigal > 0);
    CHECK(sorpigal < mornings / 3);
    // Smooth: it comes and goes over hours.
    for (int i = 0; i < 2000; ++i) {
        const double hours = i * 1.7;
        const auto now = weatherAt(rules, swamp, 5, "outc3.odm", hours);
        const auto soon = weatherAt(rules, swamp, 5, "outc3.odm", hours + 0.05);
        CHECK(std::abs(soon.fog - now.fog) < 0.1f);
    }
    // The desert seldom.
    std::vector<float> sand(rules.climates.size(), 0.0f);
    sand[mm6r::rules::climateOf(rules, 2).value()] = 1.0f;
    int dry = 0;
    for (int day = 0; day < kDays; ++day) {
        dry += weatherAt(rules, sand, 5, "outc3.odm", (day * 24.0) + 6.0).fog > 0.05f ? 1 : 0;
    }
    CHECK(dry < mornings / 5);
}

TEST_CASE("weather: the rain from a drizzle to a downpour") {
    const auto rules = mm6Weather();
    std::vector<float> temperate(rules.climates.size(), 0.0f);
    temperate[mm6r::rules::climateOf(rules, 0).value()] = 1.0f;
    int light = 0;
    int heavy = 0;
    for (int i = 0; i < 5000; ++i) {
        const auto now = weatherAt(rules, temperate, 9, "oute3.odm", i * rules.changeHours);
        if (now.rain > 0.0f) {
            CHECK(now.rain >= rules.drizzle - 0.0001f);
            light += now.rain < 0.4f ? 1 : 0;
            heavy += now.rain > 0.8f ? 1 : 0;
        }
    }
    CHECK(light > 10);
    CHECK(heavy > 10);
}

TEST_CASE("weather: our own weather goes smoothly, keeps for a while, and differs by map and climate") {
    const auto rules = mm6Weather();
    const auto temperate = mm6r::rules::climateOf(rules, 0).value();
    const auto desert = mm6r::rules::climateOf(rules, 2).value();
    const auto snow = mm6r::rules::climateOf(rules, 1).value();
    CHECK_FALSE(mm6r::rules::climateOf(rules, 5).has_value()); // the water
    std::vector<float> shares(rules.climates.size(), 0.0f);
    shares[temperate] = 1.0f;
    // By a rainy climate's edge: a little of the swamp.
    std::vector<float> edge(rules.climates.size(), 0.0f);
    edge[temperate] = 0.9f;
    edge[mm6r::rules::climateOf(rules, 7).value()] = 0.1f;
    // The same for the same arguments.
    const auto a = weatherAt(rules, shares, 7, "oute3.odm", 100.25);
    const auto b = weatherAt(rules, shares, 7, "OUTE3.ODM", 100.25);
    CHECK(a.cover == doctest::Approx(b.cover));
    // Smooth: an hour's change is small; over many days every sky state is seen
    // in about its share, and the weather often stays from one change to the next.
    std::vector<int> seen(rules.skyStates.size(), 0);
    int stayed = 0;
    int rained = 0;
    constexpr int kChanges = 3000;
    for (int i = 0; i < kChanges; ++i) {
        const double hours = i * rules.changeHours;
        const auto now = weatherAt(rules, shares, 7, "oute3.odm", hours);
        const auto later = weatherAt(rules, shares, 7, "oute3.odm", hours + 0.25);
        CHECK(std::abs(later.cover - now.cover) < 0.05f);
        for (std::size_t s = 0; s < rules.skyStates.size(); ++s) {
            if (std::abs(rules.skyStates[s].cover - now.cover) < 0.01f) {
                ++seen[s];
            }
        }
        const auto next = weatherAt(rules, shares, 7, "oute3.odm", hours + rules.changeHours);
        stayed += std::abs(next.cover - now.cover) < 0.01f ? 1 : 0;
        rained += now.rain > 0.0f ? 1 : 0;
        // No rain from a sky clearer than the state before the rainy one.
        if (now.cover <= rules.skyStates[rules.skyStates.size() - 2].cover + 0.001f) {
            CHECK(now.rain == 0.0f);
        }
        const auto mixed = weatherAt(rules, edge, 7, "oute3.odm", hours);
        if (mixed.cover <= rules.skyStates[rules.skyStates.size() - 2].cover + 0.001f) {
            CHECK(mixed.rain == 0.0f);
        }
    }
    for (std::size_t s = 0; s < seen.size(); ++s) {
        CHECK(std::abs((seen[s] * 100.0 / kChanges) - rules.climates[temperate].chances[s]) < 4.0);
    }
    CHECK(stayed > kChanges * 0.7);
    CHECK(std::abs((rained * 100.0 / kChanges) - (rules.climates[temperate].chances.back() * 0.5)) < 3.0);
    // Another map, another weather.
    int differs = 0;
    for (int i = 0; i < 100; ++i) {
        differs += std::abs(weatherAt(rules, shares, 7, "oute3.odm", i * 24.0).cover -
                            weatherAt(rules, shares, 7, "outd3.odm", i * 24.0).cover) > 0.01f
                       ? 1
                       : 0;
    }
    CHECK(differs > 30);
    // The desert never rains and is mostly clear; the snow never rains and is
    // mostly overcast; half of each, between.
    std::vector<float> sand(rules.climates.size(), 0.0f);
    sand[desert] = 1.0f;
    std::vector<float> snowy(rules.climates.size(), 0.0f);
    snowy[snow] = 1.0f;
    std::vector<float> half(rules.climates.size(), 0.0f);
    half[desert] = 0.5f;
    half[snow] = 0.5f;
    float sandCover = 0.0f;
    float snowCover = 0.0f;
    for (int i = 0; i < 500; ++i) {
        const double hours = i * 13.0;
        const auto dry = weatherAt(rules, sand, 7, "outb3.odm", hours);
        const auto cold = weatherAt(rules, snowy, 7, "outb3.odm", hours);
        const auto between = weatherAt(rules, half, 7, "outb3.odm", hours);
        CHECK(dry.rain == 0.0f);
        CHECK(cold.rain == 0.0f);
        CHECK(between.cover == doctest::Approx((dry.cover + cold.cover) / 2.0f));
        sandCover += dry.cover;
        snowCover += cold.cover;
    }
    CHECK(sandCover / 500.0f < 0.2f);
    CHECK(snowCover / 500.0f > 0.6f);
}

TEST_CASE("weather: the wind blows one way while the weather holds and turns smoothly") {
    const auto rules = mm6Weather();
    const std::vector<float> shares(rules.climates.size(), 1.0f);
    for (int i = 0; i < 200; ++i) {
        const double hours = i * rules.changeHours;
        const auto now = weatherAt(rules, shares, 3, "oute3.odm", hours);
        CHECK(glm::length(now.wind) == doctest::Approx(1.0f).epsilon(0.001));
        const auto soon = weatherAt(rules, shares, 3, "oute3.odm", hours + 0.1);
        CHECK(glm::length(soon.wind - now.wind) < 0.05f);
    }
}
