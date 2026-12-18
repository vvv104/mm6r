#include "mm6r/render/outdoor_background.h"

#include <doctest/doctest.h>

using mm6r::Vec2;
using mm6r::render::driftClouds;
using mm6r::render::kCloudShapeSpan;
using mm6r::render::kCloudSpan;
using mm6r::render::SkyLook;

TEST_CASE(
    "driftClouds moves the clouds with the wind by the time passed, against it, in cells of their size") {
    SkyLook sky;
    sky.cloudDrift = Vec2(100.0f, 100.0f);
    driftClouds(sky, 0.0f, 0.5f, Vec2(600.0f, 0.0f), 10.0);
    // Small clouds: a cell in 6000 units; 6000 units in 10 seconds.
    CHECK(sky.cloudScale == doctest::Approx(1.0f / 6000.0f));
    CHECK(sky.cloudDrift.x == doctest::Approx(99.0f));
    CHECK(sky.cloudDrift.y == doctest::Approx(100.0f));
    CHECK(sky.cover == doctest::Approx(0.5f));
    CHECK(sky.cloudSeconds == doctest::Approx(10.0));

    // Twice the time, twice the way: the game's time running faster.
    driftClouds(sky, 1.0f, 0.5f, Vec2(0.0f, 2000.0f), 20.0);
    CHECK(sky.cloudScale == doctest::Approx(1.0f / 20000.0f));
    CHECK(sky.cloudDrift.y == doctest::Approx(98.0f));

    // No time, no way.
    driftClouds(sky, 1.0f, 0.5f, Vec2(0.0f, 2000.0f), 0.0);
    CHECK(sky.cloudDrift.y == doctest::Approx(98.0f));
}

TEST_CASE("driftClouds keeps the drift and the seconds within the spans the clouds repeat in") {
    SkyLook sky;
    sky.cloudDrift = Vec2(1.0f, 288.0f);
    sky.cloudSeconds = kCloudShapeSpan - 1.0;
    // Two cells against the wind on each axis, three seconds.
    driftClouds(sky, 0.0f, 0.0f, Vec2(4000.0f, -4000.0f), 3.0);
    CHECK(sky.cloudDrift.x == doctest::Approx(kCloudSpan - 1.0f));
    CHECK(sky.cloudDrift.y == doctest::Approx(1.0f));
    CHECK(sky.cloudSeconds == doctest::Approx(2.0));
}

TEST_CASE("waterSeconds: the waves' seconds kept within an hour") {
    CHECK(mm6r::render::waterSeconds(12.5) == doctest::Approx(12.5f));
    CHECK(mm6r::render::waterSeconds(3600.0 * 50.0 + 7.25) == doctest::Approx(7.25f));
    CHECK(mm6r::render::waterSeconds(0.0) == doctest::Approx(0.0f));
}

TEST_CASE("meanColour: the mean of the seen pixels") {
    mm6r::core::Image image(2, 1);
    image.at(0, 0) = {.r = 255, .g = 0, .b = 51, .a = 255};
    image.at(1, 0) = {.r = 0, .g = 0, .b = 153, .a = 255};
    const auto mean = mm6r::render::meanColour(image);
    CHECK(mean.r == doctest::Approx(0.5f));
    CHECK(mean.g == doctest::Approx(0.0f));
    CHECK(mean.b == doctest::Approx(0.4f));
    image.at(1, 0).a = 0; // left out
    CHECK(mm6r::render::meanColour(image).r == doctest::Approx(1.0f));
    CHECK(mm6r::render::meanColour(mm6r::core::Image()).r == doctest::Approx(0.0f));
}
