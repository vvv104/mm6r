#include "mm6r/app/minimap.h"

#include <doctest/doctest.h>

#include <algorithm>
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

TEST_CASE("indoorBackground takes MAPBACK's darkening at its edge to the circle's, flat inside") {
    // A MAPBACK whose row 80 holds the edge at x 1 (blue 0) lightening by 10 a pixel to x 22.
    mm6r::core::Image mapBack(151, 116);
    for (mm6r::u32 x = 1; x < 151; ++x) {
        mapBack.at(x, mm6r::app::kMapBackRimRow).b = static_cast<mm6r::u8>(std::min(210U, (x - 1) * 10));
    }
    const auto back = mm6r::app::indoorBackground(mapBack, 128, 2.0f);
    REQUIRE(back.width() == 128);
    CHECK(back.at(64, 64).b == 210); // the middle: flat
    CHECK(back.at(0, 64).b == 0);    // at the edge: the shape's edge
    CHECK(back.at(5, 64).b == 20);   // 5.5 pixels in: 2 of the original's
    CHECK(back.at(0, 0).b == 0);     // outside the circle: the edge's
}

TEST_CASE("outlineGrey is the exe's grey of an indoor outline by how far it is above or below the party") {
    using mm6r::app::outlineGrey;
    CHECK(outlineGrey(0.0f) == 205);    // 25 of 31
    CHECK(outlineGrey(-7.0f) == 205);   // the same step
    CHECK(outlineGrey(800.0f) == 98);   // 12 of 31
    CHECK(outlineGrey(-5000.0f) == 98); // no darker
    CHECK(outlineGrey(32.0f) == 197);   // 4 steps off: 24 of 31
    for (int height = 0; height < 900; height += 8) {
        CHECK(outlineGrey(static_cast<float>(height + 8)) <= outlineGrey(static_cast<float>(height)));
    }
}

TEST_CASE("indoorUnitsAcross is twice as far each zoom out, the exe's 1/64 a unit at the first") {
    using mm6r::app::indoorUnitsAcross;
    CHECK(indoorUnitsAcross(0) == doctest::Approx(2048.0f));
    CHECK(indoorUnitsAcross(mm6r::app::kFirstIndoorZoom) == doctest::Approx(8192.0f));
    CHECK(indoorUnitsAcross(mm6r::app::kIndoorZooms - 1) == doctest::Approx(32768.0f));
    CHECK(indoorUnitsAcross(99) == doctest::Approx(32768.0f));
}

TEST_CASE("markPixel puts a point of the map on the minimap's circle, north up") {
    const mm6r::Vec2 centre(100.0f, 100.0f);
    // 1000 units across a circle of radius 50: 10 units a pixel.
    const auto east = mm6r::app::markPixel({300.0f, 0.0f}, Vec3(100.0f, 0.0f, 0.0f), 1000.0f, centre, 50.0f);
    REQUIRE(east.has_value());
    CHECK(east->x == doctest::Approx(120.0f));
    CHECK(east->y == doctest::Approx(100.0f));
    const auto north = mm6r::app::markPixel({0.0f, 200.0f}, Vec3(0.0f), 1000.0f, centre, 50.0f);
    REQUIRE(north.has_value());
    CHECK(north->y == doctest::Approx(80.0f)); // up
    CHECK_FALSE(mm6r::app::markPixel({600.0f, 0.0f}, Vec3(0.0f), 1000.0f, centre, 50.0f).has_value());
}

TEST_CASE("eventOutline: an outline of a face clicked for an event") {
    mm6r::data::BlvMap map;
    map.faces.resize(2);
    map.faces[0].attributes = mm6r::data::BlvFace::kClickable;
    map.faces[0].extra = 0;
    map.faces[1].extra = 1;
    map.faceExtras.resize(2);
    map.faceExtras[0].event = 7;
    CHECK(mm6r::app::eventOutline(map, {.face1 = 1, .face2 = 0}));
    map.faceExtras[0].event = 0;
    CHECK_FALSE(mm6r::app::eventOutline(map, {.face1 = 1, .face2 = 0}));
    map.faces[0].attributes = 0;
    map.faceExtras[1].event = 3;
    CHECK_FALSE(mm6r::app::eventOutline(map, {.face1 = 1, .face2 = 0})); // nothing clickable
}
