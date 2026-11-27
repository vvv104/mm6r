#include "mm6r/assets/outdoor_lighting.h"

#include <doctest/doctest.h>

#include <ostream>
#include <vector>

using mm6r::Vec3;
using mm6r::assets::outdoorDarkness;
using mm6r::assets::outdoorSkyBrightness;
using mm6r::assets::partyLight;
using mm6r::assets::shadeUniform;

TEST_CASE("outdoorDarkness follows the sun by day and holds at night") {
    CHECK(outdoorDarkness(13.0f) == doctest::Approx(0.0f));     // midday
    CHECK(outdoorDarkness(5.0f) == doctest::Approx(20.0f));     // sunrise
    CHECK(outdoorDarkness(9.0f) == doctest::Approx(5.85786f));  // 20 (1 - sin 45°)
    CHECK(outdoorDarkness(17.0f) == doctest::Approx(5.85786f)); // symmetric about 13:00
    CHECK(outdoorDarkness(20.99f) == doctest::Approx(20.0f).epsilon(0.01));
    CHECK(outdoorDarkness(21.0f) == doctest::Approx(28.0f)); // night
    CHECK(outdoorDarkness(2.0f) == doctest::Approx(28.0f));
    CHECK(outdoorDarkness(4.99f) == doctest::Approx(28.0f));
    CHECK(outdoorDarkness(26.0f) == doctest::Approx(28.0f)); // wraps
    CHECK(outdoorDarkness(-11.0f) == doctest::Approx(0.0f));
}

TEST_CASE("outdoorSkyBrightness stays full by day and dims around night") {
    CHECK(outdoorSkyBrightness(12.0f) == doctest::Approx(1.0f));
    CHECK(outdoorSkyBrightness(20.0f) == doctest::Approx(1.0f));
    CHECK(outdoorSkyBrightness(20.8f) == doctest::Approx(0.37f));
    CHECK(outdoorSkyBrightness(21.0f) == doctest::Approx(0.1f));
    CHECK(outdoorSkyBrightness(23.0f) == doctest::Approx(0.1f));
    CHECK(outdoorSkyBrightness(5.0f) == doctest::Approx(0.43f));
    CHECK(outdoorSkyBrightness(6.0f) == doctest::Approx(1.0f));
}

TEST_CASE("partyLight shines only at night, 21:00 to 5:00") {
    CHECK_FALSE(partyLight(Vec3(0.0f), 12.0f).has_value());
    CHECK_FALSE(partyLight(Vec3(0.0f), 20.9f).has_value());
    CHECK_FALSE(partyLight(Vec3(0.0f), 5.0f).has_value()); // dawn: dark, but no light
    CHECK(partyLight(Vec3(0.0f), 21.0f).has_value());
    CHECK(partyLight(Vec3(0.0f), 4.9f).has_value());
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

TEST_CASE("fogShare is clear near the eye and full far off") {
    using mm6r::assets::fogShare;
    using mm6r::assets::kFogEnd;
    using mm6r::assets::kFogStart;
    CHECK(fogShare(0.0f) == doctest::Approx(0.0f));
    CHECK(fogShare(kFogStart) == doctest::Approx(0.0f));
    CHECK(fogShare((kFogStart + kFogEnd) / 2.0f) == doctest::Approx(0.5f)); // smooth, halfway
    CHECK(fogShare(kFogEnd - ((kFogEnd - kFogStart) / 4.0f)) == doctest::Approx(0.84375f));
    CHECK(fogShare(kFogEnd) == doctest::Approx(1.0f));
    CHECK(fogShare(kFogEnd * 10.0f) == doctest::Approx(1.0f));
    // Full from where the party may walk (22528 from the middle) to the map's
    // edge (32768).
    CHECK(kFogEnd <= 32768.0f - 22528.0f);
}
