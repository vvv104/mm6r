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
