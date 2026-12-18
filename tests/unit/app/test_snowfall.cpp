#include "mm6r/app/snowfall.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <numbers>

using mm6r::Vec2;
using mm6r::app::snowflakePicture;
using mm6r::app::snowflakes;

TEST_CASE("snowflakePicture: a soft round flake and a six-armed one") {
    constexpr int kSide = 32;
    const auto round = snowflakePicture(kSide, false);
    REQUIRE(round.width() == kSide);
    CHECK(round.at(16, 16).a > 200);
    CHECK(round.at(0, 0).a == 0);
    CHECK(round.at(16, 16).r == 255);
    const auto crystal = snowflakePicture(kSide, true);
    CHECK(crystal.at(16, 16).a > 200);
    CHECK(crystal.at(0, 0).a == 0);
    // An arm straight up and down from the middle; none between two arms.
    CHECK(crystal.at(16, 2).a > 150);
    CHECK(crystal.at(16, 29).a > 150);
    CHECK(crystal.at(29, 16).a < 60);
}

TEST_CASE("snowflakes: flakes of three sizes over the view, falling and back at the top") {
    const Vec2 view(1280.0f, 688.0f);
    const auto now = snowflakes(5.0, 0.0f, 0.0f, 0.9f, view);
    CHECK(now.size() > 500);
    CHECK(now.size() <= 1000);
    for (const auto& flake : now) {
        CHECK(flake.position.x >= 0.0f);
        CHECK(flake.position.x < view.x);
        CHECK(flake.position.y >= -flake.size.y);
        CHECK(flake.position.y <= view.y);
    }
    CHECK(std::ranges::any_of(now, [](const auto& flake) { return flake.size.x == 2.0f; }));
    CHECK(std::ranges::any_of(now, [](const auto& flake) { return flake.size.x == 8.0f; }));
    // A moment later most are lower.
    const auto later = snowflakes(5.01, 0.0f, 0.0f, 0.9f, view);
    std::size_t lower = 0;
    for (std::size_t i = 0; i < std::min(now.size(), later.size()); ++i) {
        lower += later[i].position.y > now[i].position.y ? 1 : 0;
    }
    CHECK(lower > now.size() / 4);
    CHECK(snowflakes(5.0, 0.0f, 0.0f, 0.9f, Vec2(0.0f)).empty());
}

TEST_CASE("snowflakes: a full turn of the view brings them back") {
    const Vec2 view(1280.0f, 688.0f);
    const auto now = snowflakes(5.0, 0.0f, 0.0f, 0.9f, view);
    const auto turned = snowflakes(5.0, 2.0f * std::numbers::pi_v<float>, 0.0f, 0.9f, view);
    // But for those at the edge, rounded out of or into the view.
    CHECK(std::max(now.size(), turned.size()) - std::min(now.size(), turned.size()) <= 2);
}
