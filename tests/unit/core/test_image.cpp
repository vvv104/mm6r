#include "mm6r/core/image.h"

#include <doctest/doctest.h>

#include <ostream>

using mm6r::core::downsample;
using mm6r::core::Image;
using mm6r::core::Rgba8;

TEST_CASE("core: downsample averages 2x2 blocks") {
    Image image(4, 2);
    image.at(0, 0) = {0, 0, 0, 255};
    image.at(1, 0) = {100, 0, 0, 255};
    image.at(0, 1) = {0, 100, 0, 255};
    image.at(1, 1) = {100, 100, 200, 255};
    image.at(2, 0) = {200, 200, 200, 255}; // right block: one opaque pixel
    const Image half = downsample(image);
    REQUIRE(half.width() == 2);
    REQUIRE(half.height() == 1);
    CHECK(half.at(0, 0) == Rgba8{50, 50, 50, 255});
    // Transparent pixels do not darken the colour; alpha is averaged.
    CHECK(half.at(1, 0) == Rgba8{200, 200, 200, 64});
}

TEST_CASE("core: downsample keeps at least one pixel per dimension") {
    Image line(3, 1);
    line.at(0, 0) = {10, 10, 10, 255};
    line.at(1, 0) = {30, 30, 30, 255};
    line.at(2, 0) = {90, 90, 90, 255};
    const Image half = downsample(line);
    REQUIRE(half.width() == 1);
    REQUIRE(half.height() == 1);
    CHECK(half.at(0, 0) == Rgba8{20, 20, 20, 255});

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
