#include "mm6r/ui/shapes.h"

#include <doctest/doctest.h>

#include <ostream>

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

TEST_CASE("ovalArc is a band on one side of the oval's edge") {
    const auto left = mm6r::ui::ovalArc(60, 80, 6.0f, ArcSide::Left, 70.0f);
    REQUIRE(left.width() == 60);
    CHECK(left.at(2, 40).a == 255); // on the band, at the middle of the left
    CHECK(left.at(30, 40).a == 0);  // inside the oval
    CHECK(left.at(57, 40).a == 0);  // the other side
    CHECK(left.at(30, 1).a == 0);   // the top is past the span
    CHECK(left.at(2, 40).r == 255); // white, for tinting
    const auto right = mm6r::ui::ovalArc(60, 80, 6.0f, ArcSide::Right, 70.0f);
    CHECK(right.at(57, 40).a == 255);
    CHECK(right.at(2, 40).a == 0);
}

TEST_CASE("arcRows: the rows an arc of a span covers") {
    const auto [top, bottom] = mm6r::ui::arcRows(90.0f);
    CHECK(top == doctest::Approx(0.0f));
    CHECK(bottom == doctest::Approx(1.0f));
    const auto [top30, bottom30] = mm6r::ui::arcRows(30.0f);
    CHECK(top30 == doctest::Approx(0.25f));
    CHECK(bottom30 == doctest::Approx(0.75f));
}
