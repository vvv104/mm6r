#include "mm6r/rules/weather.h"

#include <doctest/doctest.h>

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

TEST_CASE("weather: a map's fog by the letters of its name, rolled from 100, as the exe") {
    const auto rules = mm6Weather();
    // New Sorpigal (e3): 10, 5, 0 of 100.
    CHECK(rollFog(rules, "oute3.odm", rolling({9})) == Fog{.start = 4096, .end = 8192});
    CHECK(rollFog(rules, "oute3.odm", rolling({10})) == Fog{.start = 0, .end = 4096});
    CHECK_FALSE(rollFog(rules, "oute3.odm", rolling({15})).has_value());
    // The Mire of the Damned (c3) always: 20, 30, 50.
    CHECK(rollFog(rules, "OUTC3.ODM", rolling({99})) == Fog{.start = 0, .end = 2048});
    // B1: 30, 20, 10.
    CHECK(rollFog(rules, "outb1.odm", rolling({55})) == Fog{.start = 0, .end = 2048});
    CHECK_FALSE(rollFog(rules, "outb1.odm", rolling({60})).has_value());
    // Another name: the last column and the third row (e3).
    CHECK(rollFog(rules, "zarena", rolling({9})) == Fog{.start = 4096, .end = 8192});
}

TEST_CASE("weather: the fog covers by its distance to the deepest level, seen only by day, as the exe") {
    const auto rules = mm6Weather();
    const Fog fog{.start = 4096, .end = 8192};
    CHECK(fogShare(rules, fog, 1000.0f) == doctest::Approx(0.0f));
    CHECK(fogShare(rules, fog, 6144.0f) == doctest::Approx(13.5f / 31.0f));
    CHECK(fogShare(rules, fog, 9000.0f) == doctest::Approx(27.0f / 31.0f));
    CHECK_FALSE(fogSeen(rules, 4.9f));
    CHECK(fogSeen(rules, 5.0f));
    CHECK(fogSeen(rules, 20.9f));
    CHECK_FALSE(fogSeen(rules, 21.0f));
    CHECK(rules.colour == std::array{128, 128, 128});
    CHECK(rules.rollHour == 3);
    CHECK_FALSE(mm6r::rules::parseWeatherRules(R"({"weather": {}})", "bad.json").ok());
}
