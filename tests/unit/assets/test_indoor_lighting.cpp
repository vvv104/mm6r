#include "mm6r/assets/indoor_lighting.h"

#include <doctest/doctest.h>

#include <ostream>
#include <vector>

using mm6r::Vec3;
using mm6r::assets::PointLight;
using mm6r::assets::shade;

TEST_CASE("indoorLights takes the lights from the sector light lists") {
    mm6r::data::BlvMap map;
    map.lights = {{.position = {10, 20, 30}, .flags = 0, .brightness = 31, .radius = 256},
                  {.position = {-5, 0, 7}, .flags = 0, .brightness = 31, .radius = 64}};
    map.sectors.resize(3);
    map.sectors[2].lights = {1, 0};
    const auto lights = mm6r::assets::indoorLights(map);
    REQUIRE(lights.size() == 2);
    CHECK(lights[0].position.x == doctest::Approx(-5.0f));
    CHECK(lights[0].radius == doctest::Approx(64.0f));
    CHECK(lights[0].sector == 2);
    CHECK(lights[0].listed); // it lights the faces of its sector alone
    CHECK(lights[1].brightness == doctest::Approx(31.0f));
    map.lights[1].flags = mm6r::data::BlvLight::kOff;
    CHECK(mm6r::assets::indoorLights(map).size() == 1);
}

TEST_CASE("shade darkens with depth up to the sector darkness") {
    const Vec3 point(0.0f);
    CHECK(shade(19.0f, 0.0f, point, {}) == doctest::Approx(1.0f));
    CHECK(shade(22.0f, 275.0f, point, {}) == doctest::Approx(20.0f / 31.0f)); // half way: level 11
    CHECK(shade(19.0f, 800.0f, point, {}) == doctest::Approx(12.0f / 31.0f)); // past 550: level 19
    CHECK(shade(31.0f, 5000.0f, point, {}) == doctest::Approx(0.0f));
    CHECK(shade(0.0f, 5000.0f, point, {}) == doctest::Approx(1.0f));
}

TEST_CASE("shade brightens near lights") {
    const std::vector<PointLight> lights{
        {.position = {100.0f, 0.0f, 0.0f}, .radius = 200.0f, .brightness = 31.0f}};
    // At the light: level 0; half way to its radius: level 15.5.
    CHECK(shade(28.0f, 2000.0f, {100.0f, 0.0f, 0.0f}, lights) == doctest::Approx(1.0f));
    CHECK(shade(28.0f, 2000.0f, {200.0f, 0.0f, 0.0f}, lights) == doctest::Approx(15.5f / 31.0f));
    // Outside its radius it does nothing; it never darkens.
    CHECK(shade(28.0f, 2000.0f, {400.0f, 0.0f, 0.0f}, lights) == doctest::Approx(3.0f / 31.0f));
    CHECK(shade(22.0f, 125.0f, {200.0f, 0.0f, 0.0f}, lights) == doctest::Approx(26.0f / 31.0f)); // level 5
    const std::vector<PointLight> dark{
        {.position = {0.0f, 0.0f, 0.0f}, .radius = 200.0f, .brightness = -31.0f}};
    CHECK(shade(22.0f, 125.0f, {0.0f, 0.0f, 0.0f}, dark) == doctest::Approx(26.0f / 31.0f));
}

TEST_CASE("nearestLights keeps the nearest lights of the flagged sectors") {
    const std::vector<PointLight> lights{
        {.position = {500.0f, 0.0f, 0.0f}, .radius = 64.0f, .brightness = 31.0f, .sector = 1},
        {.position = {100.0f, 0.0f, 0.0f}, .radius = 64.0f, .brightness = 31.0f, .sector = 2},
        {.position = {50.0f, 0.0f, 0.0f}, .radius = 64.0f, .brightness = 31.0f, .sector = 3},
        {.position = {300.0f, 0.0f, 0.0f}, .radius = 64.0f, .brightness = 31.0f, .sector = 1},
    };
    auto picked = mm6r::assets::nearestLights(lights, {}, Vec3(0.0f), 2);
    REQUIRE(picked.size() == 2);
    CHECK(picked[0].sector == 3);
    CHECK(picked[1].sector == 2);

    picked = mm6r::assets::nearestLights(lights, {false, true, false, false}, Vec3(0.0f), 8);
    REQUIRE(picked.size() == 2);
    CHECK(picked[0].position.x == doctest::Approx(300.0f));
    CHECK(picked[1].position.x == doctest::Approx(500.0f));
}
