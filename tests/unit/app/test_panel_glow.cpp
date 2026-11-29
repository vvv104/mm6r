#include "mm6r/app/panel_glow.h"

#include <doctest/doctest.h>

#include <array>
#include <ostream>

using mm6r::core::Image;
using mm6r::core::Rgba8;

namespace {

constexpr Rgba8 kStone{.r = 90, .g = 90, .b = 90, .a = 255};
constexpr Rgba8 kRed{.r = 200, .g = 20, .b = 20, .a = 255};
constexpr Rgba8 kStar{.r = 255, .g = 255, .b = 255, .a = 255};

// Stone with an apple at (1..2, 1..2) and a star at `star`.
Image frame(int star) {
    Image image(4, 4);
    for (auto& pixel : image.pixels()) {
        pixel = kStone;
    }
    for (mm6r::u32 y = 1; y <= 2; ++y) {
        for (mm6r::u32 x = 1; x <= 2; ++x) {
            image.at(x, y) = kRed;
        }
    }
    image.pixels().at(static_cast<std::size_t>(star)) = kStar;
    return image;
}

} // namespace

TEST_CASE("the sparkles of a glimmer are what changes from frame to frame") {
    const std::array frames{frame(0), frame(3), frame(5), frame(15)};
    const auto steady = mm6r::app::steadyOf(frames);
    CHECK(steady.at(0, 0) == kStone);
    CHECK(steady.at(1, 1) == kRed);
    const auto sparkles = mm6r::app::sparklesOf(frames, 2);
    // Only the star of the third frame, over the apple at (1, 1): the stone
    // and the apple left out.
    CHECK(sparkles.at(1, 1).a == 255);
    CHECK(sparkles.at(1, 1) == kStar);
    CHECK(sparkles.at(0, 0).a == 0);
    CHECK(sparkles.at(2, 2).a == 0);
    CHECK(sparkles.at(3, 3).a == 0);
}

TEST_CASE("the middle of the apple's red, and of nothing") {
    const auto middle = mm6r::app::middleOf(frame(0), mm6r::app::appleRed);
    CHECK(middle.value_or(mm6r::Vec2(0.0f)).x == doctest::Approx(2.0f));
    CHECK(middle.value_or(mm6r::Vec2(0.0f)).y == doctest::Approx(2.0f));
    CHECK_FALSE(mm6r::app::middleOf(frame(0), mm6r::app::coinGold).has_value());
    CHECK(mm6r::app::appleRed(kRed));
    CHECK_FALSE(mm6r::app::appleRed(kStone));
    CHECK(mm6r::app::coinGold(Rgba8{.r = 230, .g = 180, .b = 40, .a = 255}));
}
