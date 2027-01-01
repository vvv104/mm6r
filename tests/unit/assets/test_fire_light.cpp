#include "mm6r/assets/fire_light.h"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <optional>
#include <vector>

using mm6r::Vec3;
using mm6r::assets::FireLight;

TEST_CASE("fireFlicker stays within its range, changes smoothly and differs by seed") {
    float lowest = 10.0f;
    float highest = 0.0f;
    float largestStep = 0.0f;
    float previous = mm6r::assets::fireFlicker(0.0, 3.0f);
    bool differs = false;
    for (int i = 1; i < 6000; ++i) {
        const double seconds = i / 600.0; // 10 s at 600 a second
        const float now = mm6r::assets::fireFlicker(seconds, 3.0f);
        lowest = std::min(lowest, now);
        highest = std::max(highest, now);
        largestStep = std::max(largestStep, std::abs(now - previous));
        previous = now;
        differs = differs || std::abs(now - mm6r::assets::fireFlicker(seconds, 11.0f)) > 0.05f;
    }
    CHECK(lowest >= mm6r::assets::kFlickerLow - 1e-4f);
    CHECK(highest <= mm6r::assets::kFlickerHigh + 1e-4f);
    // It does flicker, over most of its range.
    CHECK(highest - lowest > 0.6f * (mm6r::assets::kFlickerHigh - mm6r::assets::kFlickerLow));
    // Smoothly: no jump between frames.
    CHECK(largestStep < 0.02f);
    CHECK(differs);
}

TEST_CASE("fireLightAt: falls off to nothing at the radius, by how a face turns, half on a sprite") {
    const std::array<FireLight, 1> lights{
        {{.position = Vec3(0.0f, 0.0f, 0.0f), .radius = 100.0f, .colour = Vec3(1.0f, 0.5f, 0.25f)}}};
    // A wall facing the fire straight, 50 away: a quarter.
    const Vec3 facing = mm6r::assets::fireLightAt(Vec3(50.0f, 0.0f, 0.0f), Vec3(-2.0f, 0.0f, 0.0f), lights);
    CHECK(facing.x == doctest::Approx(0.25f));
    CHECK(facing.y == doctest::Approx(0.125f));
    // Turned away: none; at the radius: none.
    CHECK(mm6r::assets::fireLightAt(Vec3(50.0f, 0.0f, 0.0f), Vec3(1.0f, 0.0f, 0.0f), lights).x == 0.0f);
    CHECK(mm6r::assets::fireLightAt(Vec3(100.0f, 0.0f, 0.0f), Vec3(-1.0f, 0.0f, 0.0f), lights).x == 0.0f);
    // At 60 degrees: half of facing.
    const float c = std::cos(1.0471976f);
    const Vec3 slanted =
        mm6r::assets::fireLightAt(Vec3(50.0f, 0.0f, 0.0f), Vec3(-c, std::sin(1.0471976f), 0.0f), lights);
    CHECK(slanted.x == doctest::Approx(0.125f));
    // A sprite: half.
    CHECK(mm6r::assets::fireLightAt(Vec3(50.0f, 0.0f, 0.0f), Vec3(0.0f), lights).x ==
          doctest::Approx(0.125f));
}

TEST_CASE("nearestFireLights takes the nearest of the flagged sectors") {
    const std::vector<FireLight> lights{{.position = Vec3(300.0f, 0.0f, 0.0f), .radius = 1.0f, .sector = 1},
                                        {.position = Vec3(100.0f, 0.0f, 0.0f), .radius = 2.0f, .sector = 2},
                                        {.position = Vec3(200.0f, 0.0f, 0.0f), .radius = 3.0f, .sector = 1},
                                        {.position = Vec3(50.0f, 0.0f, 0.0f), .radius = 4.0f, .sector = 0}};
    const auto all = mm6r::assets::nearestFireLights(lights, {}, Vec3(0.0f), 3);
    REQUIRE(all.size() == 3);
    CHECK(all[0].radius == 4.0f);
    CHECK(all[1].radius == 2.0f);
    CHECK(all[2].radius == 3.0f);
    const auto flagged = mm6r::assets::nearestFireLights(lights, {false, true, false}, Vec3(0.0f), 8);
    REQUIRE(flagged.size() == 3);
    CHECK(flagged[0].radius == 4.0f);
    CHECK(flagged[1].radius == 3.0f);
    CHECK(flagged[2].radius == 1.0f);
}

TEST_CASE("nearestFireLights fades the farthest taken toward the nearest left out") {
    const Vec3 white(1.0f);
    const std::vector<FireLight> lights{{.position = Vec3(100.0f, 0.0f, 0.0f), .colour = white},
                                        {.position = Vec3(290.0f, 0.0f, 0.0f), .colour = white},
                                        {.position = Vec3(300.0f, 0.0f, 0.0f), .colour = white}};
    const auto two = mm6r::assets::nearestFireLights(lights, {}, Vec3(0.0f), 2);
    REQUIRE(two.size() == 2);
    // The nearest far from the one left out: whole.
    CHECK(two[0].colour.x == doctest::Approx(1.0f));
    // 10 nearer than it, of a fade over 75: almost dark.
    CHECK(two[1].colour.x == doctest::Approx(10.0f / 75.0f));
    // None left out: none fades.
    const auto all = mm6r::assets::nearestFireLights(lights, {}, Vec3(0.0f), 3);
    CHECK(all[2].colour.x == doctest::Approx(1.0f));
}

TEST_CASE("objectFireLight: whole in flight; a burst flares and dies with its life") {
    const mm6r::assets::ObjectLight kind{.object = 1050, .light = 1000.0f, .strength = 2.0f};
    const auto flying = mm6r::assets::objectFireLight(kind, Vec3(1.0f, 2.0f, 3.0f), std::nullopt, 1.0f);
    CHECK(flying.position == Vec3(1.0f, 2.0f, 3.0f));
    CHECK(flying.radius == doctest::Approx(1000.0f));
    CHECK(flying.colour.x == doctest::Approx(2.0f * mm6r::assets::kFireColour.x));
    const auto start = mm6r::assets::objectFireLight(kind, Vec3(0.0f), 1.0f, 1.0f);
    CHECK(start.radius == doctest::Approx(1000.0f));
    CHECK(start.colour.y == doctest::Approx(2.0f * mm6r::assets::kFireColour.y));
    const auto half = mm6r::assets::objectFireLight(kind, Vec3(0.0f), 0.5f, 0.9f);
    CHECK(half.radius == doctest::Approx(750.0f));
    CHECK(half.colour.x == doctest::Approx(2.0f * 0.5f * 0.9f * mm6r::assets::kFireColour.x));
    const auto end = mm6r::assets::objectFireLight(kind, Vec3(0.0f), 0.0f, 1.0f);
    CHECK(end.colour.x == doctest::Approx(0.0f));
}

TEST_CASE("objectFireLight: a fire engulfing a monster grows as it climbs, holds, and dies down from half "
          "its life") {
    const mm6r::assets::ObjectLight kind{
        .object = 1091, .light = 900.0f, .strength = 2.0f, .engulf = true, .life = 3.5f};
    const auto lit = [&](float age) {
        return mm6r::assets::objectFireLight(kind, Vec3(0.0f), 1.0f - age, 1.0f).colour.x /
               (2.0f * mm6r::assets::kFireColour.x);
    };
    CHECK(lit(0.0f) == doctest::Approx(0.0f));
    CHECK(lit(0.1f) > 0.3f);
    CHECK(lit(0.1f) < 1.0f);
    CHECK(lit(0.3f) == doctest::Approx(1.0f));
    CHECK(lit(0.5f) == doctest::Approx(1.0f));
    CHECK(lit(0.75f) == doctest::Approx(0.5f));
    CHECK(lit(1.0f) == doctest::Approx(0.0f));
    // Its reach whole while it burns.
    CHECK(mm6r::assets::objectFireLight(kind, Vec3(0.0f), 0.6f, 1.0f).radius == doctest::Approx(900.0f));
}

TEST_CASE("burnsAsPlasma: an object whose ball, burst or engulfing fire is ours") {
    const std::vector<mm6r::assets::ObjectLight> lights{
        {.object = 1030, .light = 680.0f, .ball = true},
        {.object = 1031, .light = 450.0f, .burstOf = std::uint16_t{1030}},
        {.object = 1091, .light = 900.0f, .engulf = true, .life = 1.4f},
        {.object = 1000, .light = 300.0f},
    };
    CHECK(mm6r::assets::burnsAsPlasma(lights, 1030));
    // Inferno flies nothing of ours, but its burst engulfs.
    CHECK(mm6r::assets::burnsAsPlasma(lights, 1090));
    // A light alone draws no ball; an object with no light of ours none.
    CHECK_FALSE(mm6r::assets::burnsAsPlasma(lights, 1000));
    CHECK_FALSE(mm6r::assets::burnsAsPlasma(lights, 1200));
    CHECK_FALSE(mm6r::assets::burnsAsPlasma(lights, 0));
}

TEST_CASE("burstRadius swells from the ball's size to grow times it, fast at first") {
    CHECK(mm6r::assets::burstRadius(55.0f, 2.0f, 0.0f) == doctest::Approx(55.0f));
    CHECK(mm6r::assets::burstRadius(55.0f, 2.0f, 1.0f) == doctest::Approx(110.0f));
    // Past its life, or before it, no larger nor smaller.
    CHECK(mm6r::assets::burstRadius(55.0f, 2.0f, 1.5f) == doctest::Approx(110.0f));
    CHECK(mm6r::assets::burstRadius(55.0f, 2.0f, -0.5f) == doctest::Approx(55.0f));
    // More than half its swelling in the first quarter of its life.
    CHECK(mm6r::assets::burstRadius(55.0f, 2.0f, 0.25f) > 55.0f + 27.5f);
    float last = 0.0f;
    for (int i = 0; i <= 20; ++i) {
        const float now = mm6r::assets::burstRadius(55.0f, 2.0f, static_cast<float>(i) / 20.0f);
        CHECK(now >= last);
        last = now;
    }
}

TEST_CASE("lightInView: a light seen, or its reach, unless behind the eye or off a side") {
    const Vec3 eye(0.0f);
    const Vec3 forward(1.0f, 0.0f, 0.0f);
    const Vec3 right(0.0f, -1.0f, 0.0f);
    const Vec3 up(0.0f, 0.0f, 1.0f);
    const auto seen = [&](Vec3 at, float radius) {
        return mm6r::assets::lightInView({.position = at, .radius = radius}, eye, forward, right, up, 1.0f,
                                         0.75f);
    };
    CHECK(seen(Vec3(500.0f, 0.0f, 0.0f), 10.0f));
    // Behind the eye: only if its reach comes forward past it.
    CHECK_FALSE(seen(Vec3(-500.0f, 0.0f, 0.0f), 100.0f));
    CHECK(seen(Vec3(-50.0f, 0.0f, 0.0f), 100.0f));
    // Off to the right, past the 45 degree side: seen by its reach only.
    CHECK_FALSE(seen(Vec3(100.0f, -300.0f, 0.0f), 100.0f));
    CHECK(seen(Vec3(100.0f, -300.0f, 0.0f), 200.0f));
    // Above, past the side going up 0.75 a unit ahead.
    CHECK_FALSE(seen(Vec3(100.0f, 0.0f, 200.0f), 50.0f));
    CHECK(seen(Vec3(100.0f, 0.0f, 200.0f), 120.0f));
}
