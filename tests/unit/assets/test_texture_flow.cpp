#include "mm6r/assets/texture_flow.h"

#include <doctest/doctest.h>

#include <cmath>
#include <ostream>

using mm6r::assets::acrossStreaks;
using mm6r::core::Image;
using mm6r::core::Rgba8;

namespace {

// Bands of brightness changing along `dx`, `dy` (a stripe pattern).
Image bands(int dx, int dy) {
    Image image(32, 32);
    for (mm6r::u32 y = 0; y < 32; ++y) {
        for (mm6r::u32 x = 0; x < 32; ++x) {
            const int phase = ((static_cast<int>(x) * dx) + (static_cast<int>(y) * dy)) / 4;
            const auto value = static_cast<mm6r::u8>((phase % 2) == 0 ? 40 : 220);
            image.at(x, y) = Rgba8{.r = value, .g = value, .b = value, .a = 255};
        }
    }
    return image;
}

} // namespace

TEST_CASE("acrossStreaks points across horizontal and vertical bands") {
    const auto acrossRows = acrossStreaks(bands(0, 1)); // bands along u, changing along v
    CHECK(std::abs(acrossRows.x) == doctest::Approx(0.0f).epsilon(0.01));
    CHECK(acrossRows.y == doctest::Approx(1.0f).epsilon(0.01));

    const auto acrossColumns = acrossStreaks(bands(1, 0));
    CHECK(acrossColumns.x == doctest::Approx(1.0f).epsilon(0.01));
    CHECK(std::abs(acrossColumns.y) == doctest::Approx(0.0f).epsilon(0.01));
}

TEST_CASE("acrossStreaks finds diagonal bands") {
    const auto diagonal = acrossStreaks(bands(1, 1));
    CHECK(diagonal.x == doctest::Approx(std::sqrt(0.5f)).epsilon(0.05));
    CHECK(diagonal.y == doctest::Approx(std::sqrt(0.5f)).epsilon(0.05));
}

TEST_CASE("acrossStreaks falls back to u for pictures without streaks") {
    const auto flat = acrossStreaks(Image(8, 8));
    CHECK(flat.x == doctest::Approx(1.0f));
    CHECK(flat.y == doctest::Approx(0.0f));
    CHECK(acrossStreaks(Image{}).x == doctest::Approx(1.0f));
}
