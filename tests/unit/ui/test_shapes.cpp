#include "mm6r/ui/shapes.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <ostream>

using mm6r::core::Image;
using mm6r::ui::ArcSide;
using mm6r::ui::TubeLayer;

namespace {

Image opaque(mm6r::u32 width, mm6r::u32 height) {
    Image image(width, height);
    for (mm6r::u32 y = 0; y < height; ++y) {
        for (mm6r::u32 x = 0; x < width; ++x) {
            image.at(x, y) = {.r = 10, .g = 20, .b = 30, .a = 255};
        }
    }
    return image;
}

} // namespace

TEST_CASE("maskOval clears the corners and keeps the middle") {
    auto image = opaque(60, 80);
    mm6r::ui::maskOval(image);
    CHECK(image.at(0, 0).a == 0);
    CHECK(image.at(59, 79).a == 0);
    CHECK(image.at(59, 0).a == 0);
    CHECK(image.at(30, 40).a == 255);
    CHECK(image.at(30, 1).a > 0);    // the top of the oval
    CHECK(image.at(1, 40).a > 0);    // its left
    CHECK(image.at(30, 40).r == 10); // colours kept
}

TEST_CASE("ovalTube: liquid lit like a cylinder along one side of the oval") {
    const auto left = mm6r::ui::ovalTube(60, 80, 8.0f, ArcSide::Left, 80.0f, TubeLayer::Liquid);
    REQUIRE(left.width() == 60);
    // Across the tube at the middle row: brightest in its middle, darker at the walls.
    const auto middle = left.at(4, 40);
    const auto wall = left.at(7, 40);
    CHECK(middle.a == 255);
    CHECK(middle.r > wall.r);
    CHECK(left.at(30, 40).a == 0); // inside the oval
    CHECK(left.at(56, 40).a == 0); // the other side
    // It reaches near the top, rounded: something above the row of 80 degrees.
    bool nearTop = false;
    for (mm6r::u32 x = 0; x < 30; ++x) {
        nearTop = nearTop || left.at(x, 2).a > 0;
    }
    CHECK(nearTop);
    const auto right = mm6r::ui::ovalTube(60, 80, 8.0f, ArcSide::Right, 80.0f, TubeLayer::Liquid);
    CHECK(right.at(55, 40).a == 255);
    CHECK(right.at(4, 40).a == 0);
}

TEST_CASE("ovalTube: the glass shows its walls more than its middle") {
    const auto glass = mm6r::ui::ovalTube(60, 80, 8.0f, ArcSide::Left, 80.0f, TubeLayer::Glass);
    CHECK(glass.at(0, 40).a > glass.at(3, 40).a); // the outer wall over the inside
    CHECK(glass.at(3, 40).a > 0);                 // the glass is there all across
}

TEST_CASE("ovalRing: a raised rim all round, lit from the top left") {
    const auto ring = mm6r::ui::ovalRing(60, 80, 6.0f);
    CHECK(ring.at(30, 40).a == 0);  // inside
    CHECK(ring.at(0, 0).a == 0);    // a corner
    CHECK(ring.at(3, 40).a == 255); // left
    CHECK(ring.at(56, 40).a == 255);
    CHECK(ring.at(30, 2).a == 255); // top
    CHECK(ring.at(30, 77).a == 255);
    // Its outer half is brighter at the top left than at the bottom right.
    CHECK(ring.at(9, 12).r > ring.at(50, 67).r); // mirrored points near the outer edge
}

TEST_CASE("roundButton: the oval's rim bent round, its face inside, the corners gone") {
    // A grey oval twice as tall as wide with a red middle.
    mm6r::core::Image oval(10, 20);
    for (mm6r::u32 y = 0; y < 20; ++y) {
        for (mm6r::u32 x = 0; x < 10; ++x) {
            oval.at(x, y) = {.r = 100, .g = 100, .b = 100, .a = 255};
        }
    }
    mm6r::core::Image face(4, 4);
    for (mm6r::u32 y = 0; y < 4; ++y) {
        for (mm6r::u32 x = 0; x < 4; ++x) {
            face.at(x, y) = {.r = 0, .g = 0, .b = 255, .a = 255};
        }
    }
    const auto button = mm6r::ui::roundButton(oval, face, 40, 0.75f, mm6r::ui::Mark::None);
    CHECK(button.at(0, 0).a == 0);     // a corner
    CHECK(button.at(20, 1).r == 100);  // the rim at the top
    CHECK(button.at(1, 20).r == 100);  // and at the left: round, not oval
    CHECK(button.at(20, 20).b == 255); // the face in the middle
    const auto plus = mm6r::ui::roundButton(oval, {}, 40, 0.75f, mm6r::ui::Mark::Plus);
    CHECK(plus.at(20, 20).r < 50);                // the mark
    CHECK(plus.at(14, 14).r > 50);                // the gold of the rim made a dome inside
    CHECK(plus.at(14, 14).r > plus.at(26, 26).r); // lit from the top left
    const auto minus = mm6r::ui::roundButton(oval, {}, 40, 0.75f, mm6r::ui::Mark::Minus);
    CHECK(minus.at(20, 12).r > 50); // no upright bar
}

TEST_CASE("ovalRing: a concave ring is lit the other way across") {
    const auto raised = mm6r::ui::ovalRing(80, 100, 8.0f);
    const auto sunk = mm6r::ui::ovalRing(80, 100, 8.0f, true);
    // At the top: the outer edge of a raised rim faces the light, of a groove
    // its inner edge does.
    CHECK(raised.at(40, 1).r > raised.at(40, 7).r);
    CHECK(sunk.at(40, 1).r < sunk.at(40, 7).r);
    CHECK(sunk.at(40, 50).a == 0); // the middle is clear
}

TEST_CASE("tubeRows: the rows a tube covers, its ends included") {
    const auto [top, bottom] = mm6r::ui::tubeRows(100, 10.0f, 90.0f);
    CHECK(top == doctest::Approx(0.0f));
    CHECK(bottom == doctest::Approx(1.0f));
    const auto [top30, bottom30] = mm6r::ui::tubeRows(100, 10.0f, 30.0f);
    CHECK(top30 == doctest::Approx((50.0f - (45.0f * 0.5f) - 5.0f) / 100.0f));
    CHECK(bottom30 == doctest::Approx((50.0f + (45.0f * 0.5f) + 5.0f) / 100.0f));
}

TEST_CASE("markedButton: the old mark wiped from its sides, the new one engraved in its place") {
    // A grey button 12 x 8, the old mark dark and one pixel bright in 3..8 x 2..6.
    mm6r::core::Image button(12, 8);
    for (auto& p : button.pixels()) {
        p = {.r = 100, .g = 100, .b = 100, .a = 255};
    }
    for (std::uint32_t y = 2; y < 6; ++y) {
        for (std::uint32_t x = 3; x < 8; ++x) {
            button.at(x, y) = {.r = 10, .g = 10, .b = 10, .a = 255};
        }
    }
    button.at(7, 5) = {.r = 220, .g = 220, .b = 220, .a = 255};
    // Without a mark: the area as its sides.
    const auto wiped = mm6r::ui::markedButton(button, {3, 2, 8, 6}, mm6r::core::Image(), 0);
    CHECK(wiped.at(5, 3).r == 100);
    CHECK(wiped.at(0, 0).r == 100); // outside: as it was
    // A mark of one opaque pixel, 1 high: in its colour in the middle, its
    // shadow below right dark as the old mark's darkest.
    mm6r::core::Image dot(1, 1);
    dot.at(0, 0) = {.r = 200, .g = 150, .b = 120, .a = 255};
    const auto marked = mm6r::ui::markedButton(button, {3, 2, 8, 6}, dot, 1);
    CHECK(marked.at(5, 3).r == 200);
    CHECK(marked.at(5, 3).g == 150);
    CHECK(marked.at(6, 4).r == 10);
    CHECK(marked.at(4, 2).r == 100);
}
