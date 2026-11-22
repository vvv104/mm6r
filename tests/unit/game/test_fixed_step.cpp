#include "mm6r/game/fixed_step.h"

#include <doctest/doctest.h>

#include <cmath>
#include <numbers>
#include <ostream>

using mm6r::game::FixedStep;
using mm6r::game::interpolate;
using mm6r::game::Placement;

TEST_CASE("FixedStep runs whole steps and carries the rest") {
    FixedStep clock(60);
    CHECK(clock.seconds() == doctest::Approx(1.0f / 60.0f));
    CHECK(clock.advance(0.01) == 0); // less than a step
    CHECK(clock.alpha() == doctest::Approx(0.6f));
    CHECK(clock.advance(0.01) == 1); // 0.02 in all
    CHECK(clock.alpha() == doctest::Approx(0.2f).epsilon(0.001));
    CHECK(clock.advance(0.05) == 3); // 0.0533 left over before: 3.2 steps
    CHECK(clock.alpha() == doctest::Approx(0.2f).epsilon(0.001));
}

TEST_CASE("FixedStep keeps exact time over many frames") {
    FixedStep clock(60);
    int steps = 0;
    for (int frame = 0; frame < 144; ++frame) {
        steps += clock.advance(1.0 / 144.0);
    }
    CHECK(steps == 60);
}

TEST_CASE("FixedStep drops the time of a stall beyond its cap") {
    FixedStep clock(60, 15);
    CHECK(clock.advance(2.0) == 15);
    CHECK(clock.alpha() < 1.0f);
    CHECK(clock.advance(0.0) == 0);
}

TEST_CASE("interpolate moves along the line and turns the short way") {
    const Placement from{.position = {0.0f, 0.0f, 0.0f}, .yaw = 0.1f};
    const Placement to{.position = {10.0f, -20.0f, 4.0f}, .yaw = 0.3f};
    const Placement half = interpolate(from, to, 0.5f);
    CHECK(half.position.x == doctest::Approx(5.0f));
    CHECK(half.position.y == doctest::Approx(-10.0f));
    CHECK(half.position.z == doctest::Approx(2.0f));
    CHECK(half.yaw == doctest::Approx(0.2f));
    CHECK(interpolate(from, to, 0.0f).yaw == doctest::Approx(0.1f));
    CHECK(interpolate(from, to, 1.0f).position.x == doctest::Approx(10.0f));

    // Across a whole turn: from just below 2 pi to just above 0.
    constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;
    const Placement before{.position = {}, .yaw = kTurn - 0.1f};
    const Placement after{.position = {}, .yaw = 0.1f};
    const float middle = interpolate(before, after, 0.5f).yaw;
    CHECK(std::abs(std::remainder(middle, kTurn)) < 0.0001f);
}
