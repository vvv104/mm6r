#include "mm6r/ui/pavilion.h"

#include <doctest/doctest.h>

#include <cmath>

using mm6r::core::Image;
using mm6r::core::Rgba8;

namespace {

Image plain(Rgba8 colour) {
    Image image(8, 16);
    for (auto& pixel : image.pixels()) {
        pixel = colour;
    }
    return image;
}

// The pixel at (x, y) units of a picture `pixels` square for 40 units.
const Rgba8& at(const Image& image, float x, float y) {
    const float perUnit = static_cast<float>(image.width()) / 40.0f;
    return image.at(static_cast<mm6r::u32>(x * perUnit), static_cast<mm6r::u32>(y * perUnit));
}

} // namespace

TEST_CASE("pavilion stands in the corner clear of the clock") {
    const auto picture = mm6r::ui::pavilion(plain({.r = 255, .g = 0, .b = 0, .a = 255}),
                                            plain({.r = 0, .g = 255, .b = 0, .a = 255}),
                                            plain({.r = 0, .g = 0, .b = 255, .a = 255}), 160);
    REQUIRE(picture.width() == 160);
    REQUIRE(picture.height() == 160);
    // Nothing over the clock's circle.
    int over = 0;
    int drawn = 0;
    for (mm6r::u32 y = 0; y < 160; ++y) {
        for (mm6r::u32 x = 0; x < 160; ++x) {
            const float ux = (static_cast<float>(x) + 0.5f) / 4.0f;
            const float uy = (static_cast<float>(y) + 0.5f) / 4.0f;
            const bool inside = std::hypot(ux - 62.0f, uy - 62.0f) < 56.0f;
            if (picture.at(x, y).a > 0) {
                ++drawn;
                over += inside ? 1 : 0;
            }
        }
    }
    CHECK(over == 0);
    CHECK(drawn > 160 * 160 / 5); // it fills the corner
    CHECK(at(picture, 39.0f, 39.0f).a == 0);
    // The door in the middle of the near wall, the plain wall at its sides and
    // along the dial, the roof above; the long wall in shade.
    const auto& door = at(picture, 6.0f, 25.0f);
    CHECK(door.r > 200);
    CHECK(door.g == 0);
    const auto& side = at(picture, 21.0f, 17.0f);
    CHECK(side.g > 100);
    CHECK(side.g < 230);
    CHECK(side.r == 0);
    const auto& roof = at(picture, 14.0f, 8.0f);
    CHECK(roof.b > 100);
    CHECK(roof.r == 0);
}

TEST_CASE("pavilion leaves out the faces of a missing texture") {
    const auto picture =
        mm6r::ui::pavilion(Image(), Image(), plain({.r = 0, .g = 0, .b = 255, .a = 255}), 80);
    CHECK(at(picture, 6.0f, 25.0f).a == 0);
    CHECK(at(picture, 14.0f, 8.0f).a > 0);
}
