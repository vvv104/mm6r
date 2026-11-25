#include "mm6r/ui/clock_face.h"

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>
#include <numbers>
#include <ostream>
#include <vector>

namespace {

using mm6r::u32;

// A font of one glyph, "1": a 2 x 4 block of ink, 4 pixels tall.
mm6r::data::Font blockFont() {
    std::vector<std::byte> bytes(0x20 + (256 * 16), std::byte{0});
    bytes[0] = std::byte{'1'};
    bytes[1] = std::byte{'1'};
    bytes[5] = std::byte{4};
    const std::size_t metrics = 0x20 + ('1' * 12);
    bytes[metrics + 4] = std::byte{2}; // its width
    for (int i = 0; i < 8; ++i) {
        bytes.push_back(std::byte{255});
    }
    return mm6r::data::Font::parse(bytes, "block.fnt").value();
}

mm6r::core::Image grey(u32 width, u32 height) {
    mm6r::core::Image image(width, height);
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            image.at(x, y) = {.r = 128, .g = 128, .b = 128, .a = 255};
        }
    }
    return image;
}

} // namespace

TEST_CASE("clockFace: parchment cut round, its middle the yellowish colour of paper") {
    const auto face = mm6r::ui::clockFace(grey(360, 300), blockFont(), 64);
    REQUIRE(face.width() == 64);
    CHECK(face.at(0, 0).a == 0);                  // a corner
    CHECK(face.at(32, 32).a == 255);              // the middle
    CHECK(face.at(32, 32).r > face.at(32, 32).b); // yellowish
}

TEST_CASE("scriptText: the text's ink scaled to the height asked") {
    const auto text = mm6r::ui::scriptText(blockFont(), "1", 8.0f, {.r = 80, .g = 40, .b = 20, .a = 255});
    CHECK(text.height() == 8);
    CHECK(text.width() == 4);
    CHECK(text.at(1, 4).a == 255);
    CHECK(text.at(1, 4).r == 80);
}

TEST_CASE("scriptText: bold strokes are a pixel of the font thicker") {
    // A glyph 3 wide whose only ink is its first column.
    std::vector<std::byte> bytes(0x20 + (256 * 16), std::byte{0});
    bytes[0] = std::byte{'l'};
    bytes[1] = std::byte{'l'};
    bytes[5] = std::byte{4};
    bytes[0x20 + ('l' * 12) + 4] = std::byte{3};
    for (int y = 0; y < 4; ++y) {
        bytes.push_back(std::byte{255});
        bytes.push_back(std::byte{0});
        bytes.push_back(std::byte{0});
    }
    const auto font = mm6r::data::Font::parse(bytes, "thin.fnt").value();
    constexpr mm6r::core::Rgba8 kInk{.r = 80, .g = 40, .b = 20, .a = 255};
    const auto thin = mm6r::ui::scriptText(font, "l", 4.0f, kInk);
    const auto bold = mm6r::ui::scriptText(font, "l", 4.0f, kInk, true);
    CHECK(thin.at(1, 2).a == 0);
    CHECK(bold.at(1, 2).a == 255);
    CHECK(bold.at(2, 2).a == 0);
}

TEST_CASE("silverHand: the hand along its angle, silver lit unevenly, nothing opposite") {
    constexpr u32 kSize = 100;
    // Pointing to three o'clock.
    const auto hand = mm6r::ui::silverHand(kSize, std::numbers::pi_v<float> / 2.0f, 45.0f, 3.0f);
    REQUIRE(hand.width() == kSize);
    CHECK(hand.at(65, 50).a > 200); // along it, on the shaft
    CHECK(hand.at(50, 20).a < 40);  // across from it, far off
    CHECK(hand.at(5, 50).a < 40);   // past its tail
    // Polished: its brightness varies across the shaft.
    int least = 255;
    int most = 0;
    for (u32 y = 45; y <= 55; ++y) {
        if (hand.at(70, y).a > 200) {
            least = std::min<int>(least, hand.at(70, y).r);
            most = std::max<int>(most, hand.at(70, y).r);
        }
    }
    CHECK(most - least > 40);
}

TEST_CASE("circleCut: a picture stretched and cut round") {
    const auto cut = mm6r::ui::circleCut(grey(10, 20), 32);
    REQUIRE(cut.width() == 32);
    CHECK(cut.at(0, 0).a == 0);
    CHECK(cut.at(16, 16).a == 255);
    CHECK(cut.at(16, 16).r == 128);
}
