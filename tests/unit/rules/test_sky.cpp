#include "mm6r/rules/sky.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <cmath>
#include <filesystem>
#include <fstream>
#include <ostream>
#include <sstream>
#include <string>

using mm6r::rules::SkyRules;

namespace {

SkyRules mm6Sky() {
    std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    std::stringstream text;
    text << file.rdbuf();
    return mm6r::rules::parseSkyRules(text.str(), "mm6.json").value();
}

} // namespace

TEST_CASE("sky: the sun rises in the east at sunrise, stands south of the zenith at noon, sets in the west") {
    const auto rules = mm6Sky();
    const auto rise = sunDirection(rules, rules.sunrise);
    CHECK(rise.x == doctest::Approx(1.0f).epsilon(0.001));
    CHECK(rise.z == doctest::Approx(0.0f).epsilon(0.001));
    const auto noon = sunDirection(rules, (rules.sunrise + rules.sunset) / 2.0);
    CHECK(noon.x == doctest::Approx(0.0f).epsilon(0.001));
    CHECK(noon.y < 0.0f); // to the south
    CHECK(std::asin(noon.z) == doctest::Approx((90.0 - rules.latitude) * 3.14159265 / 180.0).epsilon(0.001));
    const auto set = sunDirection(rules, rules.sunset);
    CHECK(set.x == doctest::Approx(-1.0f).epsilon(0.001));
    CHECK(sunDirection(rules, 14.0).x < 0.0f); // the afternoon in the west
    CHECK(sunDirection(rules, 1.0).z < 0.0f);  // the night below
    CHECK(sunDirection(rules, 12.0).z > sunDirection(rules, 8.0).z);
}

TEST_CASE("sky: the full moon rises as the sun sets, and a night later it rises later") {
    const auto rules = mm6Sky();
    // Day 16 of the month (0-based 15) is full (the calendar's full moon is days 15 to 17).
    const double fullDay = 15.0;
    CHECK(moonPhase(rules, fullDay + 0.5) == doctest::Approx(0.5).epsilon(0.01));
    CHECK(mm6r::rules::moonLight(0.5) == doctest::Approx(1.0));
    CHECK(mm6r::rules::moonLight(0.0) == doctest::Approx(0.0));
    CHECK(moonPhase(rules, 1.5) == doctest::Approx(0.0));
    CHECK(moonPhase(rules, 1.5 + rules.month) == doctest::Approx(0.0));
    // Near the full moon: up at midnight, down at noon.
    const double midnight = fullDay + 1.0;
    CHECK(moonDirection(rules, midnight).z > 0.5f);
    CHECK(moonDirection(rules, fullDay + 0.5).z < 0.0f);
    // At sunset of the full moon's day it is near the horizon in the east.
    const auto atSunset = moonDirection(rules, fullDay + (rules.sunset / 24.0) + 0.05);
    CHECK(atSunset.x > 0.4f);
    CHECK(std::abs(atSunset.z) < 0.6f);
    // The new moon goes with the sun.
    const auto withSun = moonDirection(rules, 1.5);
    CHECK(glm::dot(withSun, sunDirection(rules, 12.0)) > 0.85f);
    // From night to night it stands otherwise at the same hour.
    CHECK(moonDirection(rules, midnight).z != doctest::Approx(moonDirection(rules, midnight + 1.0).z));
}

TEST_CASE("sky: the stars turn with the sun round the pole, so that it stays among them") {
    const auto rules = mm6Sky();
    for (const double hour : {0.0, 5.0, 9.5, 12.0, 17.0, 21.0, 23.5}) {
        const auto sun = mm6r::rules::toStars(rules, hour, mm6r::rules::sunDirection(rules, hour));
        CHECK(sun.x == doctest::Approx(1.0f).epsilon(1e-4));
        CHECK(sun.y == doctest::Approx(0.0f).epsilon(1e-4));
        CHECK(sun.z == doctest::Approx(0.0f).epsilon(1e-4));
        // The pole: north, raised by the latitude; it does not turn.
        const float raised = static_cast<float>(std::sin(rules.latitude * 3.14159265 / 180.0));
        const auto pole = mm6r::rules::toStars(
            rules, hour, glm::normalize(mm6r::Vec3(0.0f, std::sqrt(1.0f - (raised * raised)), raised)));
        CHECK(pole.z == doctest::Approx(1.0f).epsilon(1e-4));
    }
    // A star in the east at sunrise is high in the south at noon, as the sun.
    const auto east = mm6r::rules::toStars(rules, rules.sunrise, mm6r::Vec3(1.0f, 0.0f, 0.0f));
    const auto noon = mm6r::rules::toStars(rules, 13.0, mm6r::rules::sunDirection(rules, 13.0));
    CHECK(glm::dot(east, noon) == doctest::Approx(1.0f).epsilon(1e-4));
}

TEST_CASE("sky: parseSkyRules refuses a sunset before the sunrise") {
    CHECK_FALSE(mm6r::rules::parseSkyRules(R"({"sky": {"latitude": 20, "sunrise": 21, "sunset": 5,
        "moon": {"month": 28, "newAt": 0, "swing": 0, "swingDays": 1}}})",
                                           "bad.json")
                    .ok());
}
