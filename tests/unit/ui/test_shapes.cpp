#include "mm6r/ui/shapes.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <ostream>
#include <vector>

using mm6r::core::Image;
using mm6r::ui::ArcSide;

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

TEST_CASE("ovalTube: the surface of a round tube along one side of the oval") {
    const auto left = mm6r::ui::ovalTube(60, 80, 8.0f, ArcSide::Left, 80.0f);
    REQUIRE(left.width() == 60);
    // Across the tube at the middle row: facing the viewer in its middle
    // (x and y of the normal 0, stored as 128), turned out at the outer wall
    // (to the left) and in at the inner one (to the right).
    const auto middle = left.at(4, 40);
    CHECK(middle.a == 255);
    // (The middle falls between pixels: half a pixel of a 4-pixel half off.)
    CHECK(std::abs(static_cast<int>(middle.r) - 128) <= 20);
    CHECK(std::abs(static_cast<int>(middle.g) - 128) <= 4);
    CHECK(left.at(0, 40).r < 64);
    CHECK(left.at(7, 40).r > 192);
    CHECK(left.at(30, 40).a == 0); // inside the oval
    CHECK(left.at(56, 40).a == 0); // the other side
    // It reaches near the top, rounded: something above the row of 80 degrees.
    bool nearTop = false;
    for (mm6r::u32 x = 0; x < 30; ++x) {
        nearTop = nearTop || left.at(x, 2).a > 0;
    }
    CHECK(nearTop);
    const auto right = mm6r::ui::ovalTube(60, 80, 8.0f, ArcSide::Right, 80.0f);
    CHECK(right.at(55, 40).a == 255);
    CHECK(right.at(4, 40).a == 0);
    CHECK(right.at(59, 40).r > 192); // its outer wall turned out, to the right
}

TEST_CASE("ovalTube: along the bottom of the oval, to each side of its lowest point") {
    const auto bottom = mm6r::ui::ovalTube(60, 80, 8.0f, ArcSide::Bottom, 30.0f);
    CHECK(bottom.at(30, 76).a == 255); // the lowest point
    CHECK(bottom.at(30, 79).g > 192);  // its outer wall turned down
    CHECK(bottom.at(30, 3).a == 0);    // the top
    CHECK(bottom.at(3, 40).a == 0);    // the sides
    CHECK(bottom.at(56, 40).a == 0);
    CHECK(bottom.at(30, 40).a == 0); // inside
    // As far to the left as to the right.
    int left = 0;
    int right = 0;
    for (mm6r::u32 y = 0; y < 80; ++y) {
        for (mm6r::u32 x = 0; x < 30; ++x) {
            left += bottom.at(x, y).a > 0 ? 1 : 0;
            right += bottom.at(59 - x, y).a > 0 ? 1 : 0;
        }
    }
    CHECK(left > 0);
    CHECK(left == right);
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

TEST_CASE("pressedButton: the old mark wiped, the shapes pressed in dark, the button's own pixels and edge") {
    // A grey button 12 x 8, transparent at its left column, the old mark dark in 3..8 x 2..6.
    mm6r::core::Image button(12, 8);
    for (auto& p : button.pixels()) {
        p = {.r = 100, .g = 100, .b = 100, .a = 255};
    }
    for (std::uint32_t y = 0; y < 8; ++y) {
        button.at(0, y) = {.r = 0, .g = 255, .b = 255, .a = 0};
    }
    for (std::uint32_t y = 2; y < 6; ++y) {
        for (std::uint32_t x = 3; x < 8; ++x) {
            button.at(x, y) = {.r = 10, .g = 10, .b = 10, .a = 255};
        }
    }
    // A square pressed in at 8..11 x 2..6, a hole cut in its middle.
    const std::vector<mm6r::ui::PressedShape> shapes{
        {.outline = {{8.0f, 2.0f}, {11.0f, 2.0f}, {11.0f, 6.0f}, {8.0f, 6.0f}}, .cut = false},
        {.outline = {{8.9f, 3.0f}, {10.1f, 3.0f}, {10.1f, 5.0f}, {8.9f, 5.0f}}, .cut = true}};
    const auto made = mm6r::ui::pressedButton(button, {3, 2, 8, 6}, shapes, 4);
    REQUIRE(made.width() == 48);
    REQUIRE(made.height() == 32);
    CHECK(made.at(3, 16).a == 0); // its transparent column, 4 wide
    CHECK(made.at(4, 16).a == 255);
    CHECK(made.at(24, 16).a == 255); // its middle
    CHECK(made.at(22, 16).r == 100); // the old mark wiped
    CHECK(made.at(4, 16).r == 100);
    // The floor of the square dark, its upper left wall darkest; the hole the copper.
    CHECK(made.at(41, 20).r < 20);
    CHECK(made.at(33, 9).r <= made.at(41, 20).r);
    CHECK(made.at(38, 16).r > 80);
}

TEST_CASE("pressedMark: another's mark stamped in, the copper bent round it, lit from the upper left") {
    // A copper button 12 x 10 of 100, a mark 6 x 6 at 3, 2 of it, four times its pixels.
    mm6r::core::Image button(12, 10);
    for (auto& p : button.pixels()) {
        p = {.r = 100, .g = 100, .b = 100, .a = 255};
    }
    mm6r::core::Image mark(6, 6);
    for (auto& p : mark.pixels()) {
        p = {.r = 0, .g = 0, .b = 0, .a = 255};
    }
    const auto made = mm6r::ui::pressedMark(button, mark, 3, 2, 4);
    REQUIRE(made.width() == 12); // at the button's own size
    REQUIRE(made.height() == 10);
    CHECK(made.at(0, 0).r == 100); // the copper away from it
    CHECK(made.at(0, 0).a == 255);
    const int floor = made.at(6, 5).r; // the mark covers 3..8 x 2..7
    CHECK(floor == doctest::Approx(20).epsilon(0.05));
    // The wall at the upper left darker than the floor, the one at the lower
    // right lighter; the copper just outside bent a little.
    CHECK(made.at(3, 5).r < floor);
    CHECK(made.at(8, 5).r > floor);
    CHECK(made.at(9, 5).r != 100);
}

TEST_CASE("engraving: the marks of Take All and Pack lie on the button") {
    constexpr mm6r::Vec2 kSize{61.0f, 28.0f};
    for (const auto which : {mm6r::ui::Engraving::TakeAll, mm6r::ui::Engraving::Pack}) {
        const auto shapes = mm6r::ui::engraving(which, kSize);
        REQUIRE_FALSE(shapes.empty());
        for (const auto& shape : shapes) {
            REQUIRE(shape.outline.size() >= 3);
            for (const auto& p : shape.outline) {
                CHECK(p.x > 0.0f);
                CHECK(p.y > 0.0f);
                CHECK(p.x < kSize.x);
                CHECK(p.y < kSize.y);
            }
        }
    }
    // Pack's frame is a line: its inside cut out.
    const auto pack = mm6r::ui::engraving(mm6r::ui::Engraving::Pack, kSize);
    CHECK(std::ranges::count_if(pack, [](const auto& shape) { return shape.cut; }) == 1);
}
