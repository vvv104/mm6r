#include "mm6r/assets/font_atlas.h"
#include "mm6r/render/canvas.h"
#include "mm6r/ui/gold_text.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <vector>

using mm6r::core::Image;
using mm6r::core::Rgba8;

namespace {

void putI32(std::vector<std::byte>& out, std::size_t at, std::int32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        out[at + i] = static_cast<std::byte>((static_cast<std::uint32_t>(value) >> (8U * i)) & 0xFFU);
    }
}

// A font of 'A' alone, 2 pixels high, 1 wide after a pixel of space: ink on
// its first row, shadow on its second.
mm6r::data::Font tinyFont() {
    std::vector<std::byte> out(0x1020 + 2, std::byte{0});
    out[0] = std::byte{'A'};
    out[1] = std::byte{'A'};
    out[5] = std::byte{2};
    putI32(out, 0x20 + ('A' * 12), 1);
    putI32(out, 0x20 + ('A' * 12) + 4, 1);
    putI32(out, 0xC20 + ('A' * 4), 0);
    out[0x1020] = std::byte{255};
    out[0x1021] = std::byte{1};
    return mm6r::data::Font::parse(out, "tiny.fnt").value();
}

// A letter 3 wide and 4 high: bright gold on top, darker below, a dark
// column right of it and a dark row under it (its shadow).
Image letter() {
    Image image(4, 5);
    for (unsigned y = 0; y < 4; ++y) {
        const auto g = static_cast<std::uint8_t>(y < 2 ? 200 : 120);
        for (unsigned x = 0; x < 3; ++x) {
            image.at(x, y) = Rgba8{.r = 240, .g = g, .b = 40, .a = 255};
        }
        image.at(3, y) = Rgba8{.r = 30, .g = 20, .b = 10, .a = 255};
    }
    for (unsigned x = 0; x < 4; ++x) {
        image.at(x, 4) = Rgba8{.r = 30, .g = 20, .b = 10, .a = 255};
    }
    return image;
}

} // namespace

TEST_CASE("The gold gradient excludes the dark pixels of the original capitals") {
    const Image one = letter();
    const std::array<const Image*, 1> letters{&one};
    const auto look = mm6r::ui::measureGold(letters);
    REQUIRE(look.rows.size() == mm6r::ui::kGoldRows);
    // Evenly from the brighter top to the darker bottom, about their means.
    CHECK(look.rows.front().g > 200);
    CHECK(look.rows.back().g < 120);
    for (std::size_t i = 1; i < look.rows.size(); ++i) {
        CHECK(look.rows[i].g <= look.rows[i - 1].g);
    }
    CHECK(look.rows.front().r == 240);
    CHECK(mm6r::ui::measureGold({}).empty());
}

TEST_CASE("Chinese text shadows scale in whole screen pixels for body text and gold labels") {
    using mm6r::render::Canvas;
    CHECK(Canvas::textShadowOffset(12) == 1);
    CHECK(Canvas::textShadowOffset(16) == 2);
    CHECK(Canvas::textShadowOffset(18) == 2);
    CHECK(Canvas::textShadowOffset(32) == 3);
}

TEST_CASE("Chinese text over the world has the Latin glyphs' shadow, dark text on parchment none") {
    using mm6r::render::Canvas;
    CHECK(Canvas::shadowsChinese(0xFFFFFFFFU)); // white, the message line
    CHECK(Canvas::shadowsChinese(0xFFFF9BFFU)); // pale yellow
    CHECK_FALSE(Canvas::shadowsChinese(0x000000FFU));
    CHECK_FALSE(Canvas::shadowsChinese(0x3C2814FFU)); // dark brown ink
}

TEST_CASE("Gold strokes retain coverage without baking an outline or shadow into the texture") {
    const Image one = letter();
    const std::array<const Image*, 1> letters{&one};
    const auto look = mm6r::ui::measureGold(letters);
    Image coverage(3, 4);
    coverage.at(1, 0).a = 128;
    coverage.at(1, 3).a = 255;
    const auto gold = mm6r::ui::paintGold(coverage, look);
    REQUIRE(gold.width() == 3);
    REQUIRE(gold.height() == 4);
    CHECK(gold.at(1, 0).g == look.rows.front().g);
    CHECK(gold.at(1, 0).a == 128);
    CHECK(gold.at(1, 3).g == look.rows[12].g);
    CHECK(gold.at(1, 3).a == 255);
    CHECK(gold.at(0, 3).a == 0);
    CHECK(gold.at(1, 2).a == 0);
    CHECK(gold.at(2, 3).a == 0);
    CHECK(gold.at(2, 1).a == 0);
}

TEST_CASE("Gold labels space glyphs without padding the ends or copying the font shadow") {
    const auto font = mm6r::assets::FontAtlas::build(tinyFont());
    const auto coverage = mm6r::ui::textCoverage(font, "AA", 1.0f, 2);
    REQUIRE(coverage.width() == 6);
    REQUIRE(coverage.height() == 2);
    CHECK(coverage.at(1, 0).a == 255);
    CHECK(coverage.at(1, 1).a == 0);
    CHECK(coverage.at(3, 0).a == 0);
    CHECK(coverage.at(5, 0).a == 255);
}
