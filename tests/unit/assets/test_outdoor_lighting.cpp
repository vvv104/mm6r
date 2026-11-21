#include "mm6r/assets/outdoor_lighting.h"

#include <doctest/doctest.h>

#include <ostream>
#include <vector>

using mm6r::Vec3;
using mm6r::assets::outdoorDarkness;
using mm6r::assets::partyLight;
using mm6r::assets::shadeUniform;

TEST_CASE("outdoorDarkness follows the hour") {
    CHECK(outdoorDarkness(12.0f) == doctest::Approx(0.0f));
    CHECK(outdoorDarkness(19.0f) == doctest::Approx(0.0f));
    CHECK(outdoorDarkness(20.0f) == doctest::Approx(7.0f));
    CHECK(outdoorDarkness(20.5f) == doctest::Approx(17.5f));
    CHECK(outdoorDarkness(21.0f) == doctest::Approx(28.0f));
    CHECK(outdoorDarkness(23.5f) == doctest::Approx(28.0f));
    CHECK(outdoorDarkness(2.0f) == doctest::Approx(28.0f));
    CHECK(outdoorDarkness(6.0f) == doctest::Approx(7.0f)); // dawn mirrors dusk
    CHECK(outdoorDarkness(7.0f) == doctest::Approx(0.0f));
    CHECK(outdoorDarkness(26.0f) == doctest::Approx(28.0f)); // wraps
    CHECK(outdoorDarkness(-4.0f) == doctest::Approx(7.0f));
}

TEST_CASE("partyLight shines only in the dark of night") {
    CHECK_FALSE(partyLight(Vec3(0.0f), 12.0f).has_value());
    CHECK_FALSE(partyLight(Vec3(0.0f), 20.0f).has_value());
    const auto light = partyLight(Vec3(10.0f, 20.0f, 30.0f), 23.0f);
    REQUIRE(light.has_value());
    CHECK(light->position.y == doctest::Approx(20.0f));
    CHECK(light->radius == doctest::Approx(mm6r::assets::kPartyLightRadius));
    CHECK(light->brightness == doctest::Approx(31.0f));
}

TEST_CASE("shadeUniform darkens evenly and brightens near lights") {
    CHECK(shadeUniform(0.0f, Vec3(5000.0f), {}) == doctest::Approx(1.0f));
    CHECK(shadeUniform(28.0f, Vec3(5000.0f), {}) == doctest::Approx(3.0f / 31.0f));
    CHECK(shadeUniform(28.0f, Vec3(0.0f), {}) == doctest::Approx(3.0f / 31.0f)); // no depth term
    const std::vector<mm6r::assets::PointLight> lights{
        {.position = Vec3(0.0f), .radius = 1000.0f, .brightness = 31.0f}};
    CHECK(shadeUniform(28.0f, Vec3(0.0f), lights) == doctest::Approx(1.0f));
    CHECK(shadeUniform(28.0f, {500.0f, 0.0f, 0.0f}, lights) == doctest::Approx(15.5f / 31.0f));
    CHECK(shadeUniform(28.0f, {2000.0f, 0.0f, 0.0f}, lights) == doctest::Approx(3.0f / 31.0f));
}
