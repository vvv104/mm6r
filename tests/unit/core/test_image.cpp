#include "mm6r/core/image.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <ostream>

using mm6r::core::clearEdge;
using mm6r::core::downsample;
using mm6r::core::drawOver;
using mm6r::core::Image;
using mm6r::core::Rgba8;
using mm6r::core::rotated;
using mm6r::core::shrunk;

namespace {

constexpr Rgba8 rgba(int r, int g, int b, int a) {
    return {.r = static_cast<mm6r::u8>(r),
            .g = static_cast<mm6r::u8>(g),
            .b = static_cast<mm6r::u8>(b),
            .a = static_cast<mm6r::u8>(a)};
}

} // namespace

TEST_CASE("core: downsample averages 2x2 blocks") {
    Image image(4, 2);
    image.at(0, 0) = rgba(0, 0, 0, 255);
    image.at(1, 0) = rgba(100, 0, 0, 255);
    image.at(0, 1) = rgba(0, 100, 0, 255);
    image.at(1, 1) = rgba(100, 100, 200, 255);
    image.at(2, 0) = rgba(200, 200, 200, 255); // right block: one opaque pixel
    const Image half = downsample(image);
    REQUIRE(half.width() == 2);
    REQUIRE(half.height() == 1);
    CHECK(half.at(0, 0) == rgba(50, 50, 50, 255));
    // Transparent pixels do not darken the colour; alpha is averaged.
    CHECK(half.at(1, 0) == rgba(200, 200, 200, 64));
}

TEST_CASE("core: downsample keeps at least one pixel per dimension") {
    Image line(3, 1);
    line.at(0, 0) = rgba(10, 10, 10, 255);
    line.at(1, 0) = rgba(30, 30, 30, 255);
    line.at(2, 0) = rgba(90, 90, 90, 255);
    const Image half = downsample(line);
    REQUIRE(half.width() == 1);
    REQUIRE(half.height() == 1);
    CHECK(half.at(0, 0) == rgba(20, 20, 20, 255));

    CHECK(downsample(Image(1, 1)).width() == 1);
    CHECK(downsample(Image()).empty());
}

TEST_CASE("bleedIntoTransparent gives transparent pixels their neighbours' colour") {
    mm6r::core::Image image(3, 1);
    image.at(0, 0) = {.r = 200, .g = 10, .b = 20, .a = 255};
    image.at(1, 0) = {.r = 255, .g = 0, .b = 255, .a = 0}; // the key's magenta
    image.at(2, 0) = {.r = 255, .g = 0, .b = 255, .a = 0};
    mm6r::core::bleedIntoTransparent(image, 1);
    CHECK(image.at(1, 0).r == 200);
    CHECK(image.at(1, 0).g == 10);
    CHECK(image.at(1, 0).a == 0); // still clear
    CHECK(image.at(2, 0).g == 0); // two away: not in one pass
    mm6r::core::Image twice(3, 1);
    twice.at(0, 0) = {.r = 200, .g = 10, .b = 20, .a = 255};
    mm6r::core::bleedIntoTransparent(twice, 2);
    CHECK(twice.at(2, 0).r == 200);
    CHECK(twice.at(2, 0).a == 0);
    CHECK(image.at(0, 0).a == 255); // the picture itself kept
}

TEST_CASE("core: drawOver lays a picture over another by its alpha, cut at the edges") {
    Image base(3, 2);
    for (auto& p : base.pixels()) {
        p = rgba(0, 0, 200, 255);
    }
    Image top(2, 2);
    top.at(0, 0) = rgba(200, 0, 0, 255);
    top.at(1, 0) = rgba(200, 0, 0, 0);
    top.at(0, 1) = rgba(200, 0, 0, 128);
    top.at(1, 1) = rgba(200, 0, 0, 255);
    drawOver(base, top, 2, 0); // only its left column lands
    CHECK(base.at(2, 0) == rgba(200, 0, 0, 255));
    CHECK(base.at(2, 1) == rgba(100, 0, 100, 255));
    CHECK(base.at(1, 0) == rgba(0, 0, 200, 255));
    drawOver(base, top, -1, -1); // only its bottom right pixel lands
    CHECK(base.at(0, 0) == rgba(200, 0, 0, 255));
    CHECK(base.at(1, 1) == rgba(0, 0, 200, 255));
    Image empty(1, 1);
    drawOver(empty, top, 0, 0);
    CHECK(empty.at(0, 0) == rgba(200, 0, 0, 255));
}

TEST_CASE("core: middleShrunk takes the middle of the shape asked, as large as fits") {
    using mm6r::core::Image;
    using mm6r::core::Rgba8;
    constexpr Rgba8 kRed{.r = 255, .g = 0, .b = 0, .a = 255};
    constexpr Rgba8 kBlue{.r = 0, .g = 0, .b = 255, .a = 255};
    // 8 x 2: blue sides of 2 round a red middle of 4; a 2 x 1 of it is
    // the middle 4 x 2, all red.
    Image wide(8, 2);
    for (mm6r::u32 y = 0; y < 2; ++y) {
        for (mm6r::u32 x = 0; x < 8; ++x) {
            wide.at(x, y) = x >= 2 && x < 6 ? kRed : kBlue;
        }
    }
    const auto middle = mm6r::core::middleShrunk(wide, 2, 1);
    REQUIRE(middle.width() == 2);
    REQUIRE(middle.height() == 1);
    CHECK(middle.at(0, 0) == kRed);
    CHECK(middle.at(1, 0) == kRed);
    // 2 x 8 tall: the middle 2 x 2 of rows 3 and 4.
    Image tall(2, 8);
    for (mm6r::u32 y = 0; y < 8; ++y) {
        for (mm6r::u32 x = 0; x < 2; ++x) {
            tall.at(x, y) = y >= 3 && y < 5 ? kRed : kBlue;
        }
    }
    const auto square = mm6r::core::middleShrunk(tall, 1, 1);
    CHECK(square.at(0, 0) == kRed);
}

TEST_CASE("core: shrunk averages what each pixel covers, by alpha") {
    Image image(4, 2);
    image.at(0, 0) = rgba(100, 0, 0, 255);
    image.at(1, 0) = rgba(0, 100, 0, 255);
    image.at(0, 1) = rgba(100, 0, 0, 255);
    image.at(1, 1) = rgba(0, 100, 0, 255);
    image.at(2, 0) = rgba(90, 90, 90, 255); // the right half: one opaque pixel of four
    const Image small = shrunk(image, 2, 1);
    REQUIRE(small.width() == 2);
    REQUIRE(small.height() == 1);
    CHECK(small.at(0, 0) == rgba(50, 50, 0, 255));
    CHECK(small.at(1, 0) == rgba(90, 90, 90, 64));
    // Not a whole share: three pixels into two, the middle one split.
    Image row(3, 1);
    row.at(0, 0) = rgba(30, 30, 30, 255);
    row.at(1, 0) = rgba(60, 60, 60, 255);
    row.at(2, 0) = rgba(90, 90, 90, 255);
    const Image two = shrunk(row, 2, 1);
    CHECK(two.at(0, 0) == rgba(40, 40, 40, 255));
    CHECK(two.at(1, 0) == rgba(80, 80, 80, 255));
    CHECK(shrunk(Image(), 0, 0).width() == 1);
}

TEST_CASE("core: rotated turns a picture clockwise on the box round it") {
    Image bar(3, 1); // a bar along x, its right end red
    bar.at(0, 0) = rgba(0, 0, 255, 255);
    bar.at(1, 0) = rgba(0, 255, 0, 255);
    bar.at(2, 0) = rgba(255, 0, 0, 255);
    const Image down = rotated(bar, 90.0f);
    REQUIRE(down.width() == 1);
    REQUIRE(down.height() == 3);
    CHECK(down.at(0, 0) == rgba(0, 0, 255, 255));
    CHECK(down.at(0, 2) == rgba(255, 0, 0, 255)); // the right end turned down
    const Image same = rotated(bar, 0.0f);
    CHECK(same.at(2, 0) == rgba(255, 0, 0, 255));
    const Image slanted = rotated(Image(10, 2), 45.0f);
    CHECK(slanted.width() == 8);
    CHECK(slanted.height() == 8);
    CHECK(slanted.at(0, 0).a == 0); // a corner off the picture
    CHECK(rotated(Image(), 30.0f).empty());
}

TEST_CASE("core: clearBlack makes every pure black pixel clear, inside too") {
    Image image(3, 1);
    image.at(0, 0) = rgba(0, 0, 0, 255);
    image.at(1, 0) = rgba(200, 100, 0, 255);
    image.at(2, 0) = rgba(1, 0, 0, 255);
    clearBlack(image);
    CHECK(image.at(0, 0).a == 0);
    CHECK(image.at(0, 0).r == 200); // the picture bled into it
    CHECK(image.at(1, 0) == rgba(200, 100, 0, 255));
    CHECK(image.at(2, 0).a == 255); // not quite black
}

TEST_CASE("core: clearEdge takes an outline off, the same colour inside kept") {
    // A white ring round black with a white pixel in the middle, on nothing.
    Image image(5, 5);
    for (mm6r::u32 y = 1; y < 4; ++y) {
        for (mm6r::u32 x = 1; x < 4; ++x) {
            image.at(x, y) = rgba(255, 255, 255, 255);
        }
    }
    image.at(2, 1) = rgba(0, 0, 0, 255);
    image.at(1, 2) = rgba(0, 0, 0, 255);
    image.at(3, 2) = rgba(0, 0, 0, 255);
    image.at(2, 3) = rgba(0, 0, 0, 255);
    clearEdge(image, rgba(255, 255, 255, 255));
    CHECK(image.at(1, 1).a == 0);
    CHECK(image.at(3, 3).a == 0);
    CHECK(image.at(2, 1) == rgba(0, 0, 0, 255));
    CHECK(image.at(2, 2) == rgba(255, 255, 255, 255)); // inside, walled off by black
    Image whole(2, 1);
    whole.at(0, 0) = rgba(255, 255, 255, 255);
    whole.at(1, 0) = rgba(255, 255, 255, 255);
    clearEdge(whole, rgba(255, 255, 255, 255)); // at the picture's edge too
    CHECK(whole.at(1, 0).a == 0);
}

TEST_CASE("core: clearGround takes the grey ground off from the edge, the colour and grey inside kept") {
    // Grey round a red cross, a grey pixel walled in by red in its middle.
    Image image(5, 5);
    for (auto& pixel : image.pixels()) {
        pixel = rgba(110, 104, 96, 255);
    }
    for (mm6r::u32 i = 1; i < 4; ++i) {
        image.at(i, 1) = rgba(200, 30, 20, 255);
        image.at(i, 3) = rgba(200, 30, 20, 255);
        image.at(1, i) = rgba(200, 30, 20, 255);
        image.at(3, i) = rgba(200, 30, 20, 255);
    }
    image.at(4, 4) = rgba(250, 250, 250, 255); // too light: kept
    mm6r::core::clearGround(image, 30, 25, 190);
    CHECK(image.at(0, 0).a == 0);
    CHECK(image.at(4, 0).a == 0);
    CHECK(image.at(2, 2).a == 255); // walled in
    CHECK(image.at(1, 1).a == 255);
    CHECK(image.at(4, 4).a == 255);
}

TEST_CASE("core: smoothedEdges makes a mark larger, its steps rounded, its colour kept") {
    // A dark staircase: the lower left triangle of a 4 x 4.
    Image image(4, 4);
    for (mm6r::u32 y = 0; y < 4; ++y) {
        for (mm6r::u32 x = 0; x <= y; ++x) {
            image.at(x, y) = rgba(40, 20, 10, 255);
        }
    }
    const auto smooth = mm6r::core::smoothedEdges(image, 4);
    REQUIRE(smooth.width() == 16);
    REQUIRE(smooth.height() == 16);
    CHECK(smooth.at(4, 12).a == 255); // deep inside
    CHECK(smooth.at(14, 1).a == 0);   // far outside
    CHECK(smooth.at(4, 12).r == 40);  // its colour
    // A step's inner corner filled in a little, its outer one cut off.
    CHECK(smooth.at(4, 3).a > 0); // was outside, by the corner of two covered pixels
    CHECK(smooth.at(3, 4).a == 255);
    CHECK(smooth.at(7, 4).a < 255); // was inside, the outer corner of a step
    const auto edge = smooth.at(4, 3);
    if (edge.a > 0) {
        CHECK(edge.r == doctest::Approx(40).epsilon(0.05));
    }
    CHECK(mm6r::core::smoothedEdges(image, 1).width() == 4);
}

TEST_CASE("core: smoothedEdges over a whole pixel makes a slope of steps two rows high straight") {
    // Covered left of a slope of a pixel every two rows: x < 2 + y / 2.
    Image image(16, 24);
    for (mm6r::u32 y = 0; y < 24; ++y) {
        for (mm6r::u32 x = 0; x < 2 + (y / 2); ++x) {
            image.at(x, y) = rgba(0, 0, 0, 255);
        }
    }
    // How much the edge (where the alpha crosses the half) of the rows of the
    // middle strays about a straight line of the slope: the spread of its
    // distance from one.
    const auto stray = [](const Image& smooth) {
        float least = 1e9f;
        float most = -1e9f;
        for (mm6r::u32 y = 24; y < 72; ++y) {
            float edge = 0.0f;
            for (mm6r::u32 x = 0; x + 1 < smooth.width(); ++x) {
                if (smooth.at(x, y).a >= 128 && smooth.at(x + 1, y).a < 128) {
                    edge = static_cast<float>(x);
                }
            }
            const float off = edge - (static_cast<float>(y) / 2.0f);
            least = std::min(least, off);
            most = std::max(most, off);
        }
        return most - least;
    };
    const float half = stray(mm6r::core::smoothedEdges(image, 4));
    const float whole = stray(mm6r::core::smoothedEdges(image, 4, 1.0f));
    CHECK(whole < half);
    CHECK(whole <= 2.0f);
}
