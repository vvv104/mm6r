#include "mm6r/app/rainfall.h"

#include <doctest/doctest.h>

#include <algorithm>

using mm6r::Vec2;
using mm6r::app::raindrops;
using mm6r::app::wetness;

TEST_CASE("raindrops: as many streaks as the rain is hard, over the view, falling") {
    const Vec2 view(1280.0f, 688.0f);
    const auto hard = raindrops(5.0, 0.0f, 0.0f, 0.9f, view, 1.0f, 0.0f);
    const auto light = raindrops(5.0, 0.0f, 0.0f, 0.9f, view, 0.25f, 0.0f);
    CHECK(hard.size() > 300);
    CHECK(light.size() < hard.size() / 2);
    CHECK(raindrops(5.0, 0.0f, 0.0f, 0.9f, view, 0.0f, 0.0f).empty());
    CHECK(raindrops(5.0, 0.0f, 0.0f, 0.9f, Vec2(0.0f), 1.0f, 0.0f).empty());
    for (const auto& drop : hard) {
        CHECK(drop.size.y > drop.size.x * 4.0f); // streaks
        CHECK(drop.position.x >= 0.0f);
        CHECK(drop.position.x < view.x);
        CHECK(drop.position.y >= -drop.size.y);
        CHECK(drop.position.y <= view.y);
    }
    // A moment later most are lower, and the wind carries them aside.
    const auto now = raindrops(5.0, 0.0f, 0.0f, 0.9f, view, 1.0f, 1.0f);
    const auto later = raindrops(5.02, 0.0f, 0.0f, 0.9f, view, 1.0f, 1.0f);
    std::size_t lower = 0;
    std::size_t right = 0;
    for (std::size_t i = 0; i < std::min(now.size(), later.size()); ++i) {
        lower += later[i].position.y > now[i].position.y ? 1 : 0;
        right += later[i].position.x > now[i].position.x ? 1 : 0;
    }
    CHECK(lower > now.size() / 2);
    CHECK(right > now.size() / 2);
}

TEST_CASE("wetness: the ground wets under the rain in minutes and dries in about an hour") {
    constexpr double kGameMinute = 2.0; // seconds of the game's run
    float wet = 0.0f;
    wet = wetness(wet, 1.0f, 10.0 * kGameMinute);
    CHECK(wet > 0.5f);
    CHECK(wet <= 1.0f);
    const float soaked = wetness(0.0f, 1.0f, 600.0 * kGameMinute);
    CHECK(soaked == doctest::Approx(1.0f).epsilon(0.01));
    const float later = wetness(soaked, 0.0f, 10.0 * kGameMinute);
    CHECK(later > 0.7f);
    CHECK(wetness(soaked, 0.0f, 180.0 * kGameMinute) < 0.1f);
    // Light rain wets it less.
    CHECK(wetness(0.0f, 0.3f, 600.0 * kGameMinute) == doctest::Approx(0.3f).epsilon(0.02));
}
