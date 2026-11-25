#include "mm6r/app/minimap.h"

#include <doctest/doctest.h>

#include <numbers>
#include <ostream>

using mm6r::Vec3;

TEST_CASE("overviewPixel puts a point of an outdoor map on its picture") {
    // Checked on oute3: the Knife Shoppe falls in the town, the start on its road.
    const auto middle = mm6r::app::overviewPixel(Vec3(0.0f));
    CHECK(middle.x == doctest::Approx(256.0f));
    CHECK(middle.y == doctest::Approx(256.0f));
    const auto start = mm6r::app::overviewPixel(Vec3(-9728.0f, -11319.0f, 160.0f));
    CHECK(start.x == doctest::Approx(180.0f));
    CHECK(start.y == doctest::Approx(344.43f).epsilon(0.001));
    CHECK(mm6r::app::overviewPixel(Vec3(-32768.0f, 32768.0f, 0.0f)).x == doctest::Approx(0.0f));
}

TEST_CASE("mapArrow picks the arrow of the way the party faces") {
    constexpr float kPi = std::numbers::pi_v<float>;
    CHECK(mm6r::app::mapArrow(0.0f) == 8);        // east
    CHECK(mm6r::app::mapArrow(kPi / 4.0f) == 1);  // north-east
    CHECK(mm6r::app::mapArrow(kPi / 2.0f) == 2);  // north
    CHECK(mm6r::app::mapArrow(kPi) == 4);         // west
    CHECK(mm6r::app::mapArrow(-kPi / 2.0f) == 6); // south
    CHECK(mm6r::app::mapArrow(2.0f * kPi) == 8);  // a whole turn
    CHECK(mm6r::app::mapArrow(0.3f) == 8);        // nearer east than north-east
}

TEST_CASE("widestWindow keeps the minimap on the map's picture at the edge the party walks to") {
    // New Sorpigal's edge, 22528: 10240 units, 80 pixels, of picture beyond it on each side.
    CHECK(mm6r::app::widestWindow(22528.0f) == 160);
    CHECK(mm6r::app::widestWindow(0.0f) == 512);
}
