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
    const auto face = mm6r::ui::clockFace(grey(360, 300), {}, 64);
    REQUIRE(face.width() == 64);
    CHECK(face.at(0, 0).a == 0);                  // a corner
    CHECK(face.at(32, 32).a == 255);              // the middle
    CHECK(face.at(32, 32).r > face.at(32, 32).b); // yellowish
}

TEST_CASE("steeled: a picture in a cool steel grey, as light as it was, its alpha kept") {
    auto face = mm6r::ui::clockFace(grey(360, 300), {}, 64);
    face.at(1, 1) = {.r = 10, .g = 20, .b = 30, .a = 77};
    const auto steel = mm6r::ui::steeled(face);
    REQUIRE(steel.width() == face.width());
    const auto& middle = steel.at(32, 32);
    CHECK(middle.a == 255);
    CHECK(middle.b > middle.r); // cool, no longer yellowish
    CHECK(middle.g >= middle.r);
    const auto light = [](const mm6r::core::Rgba8& p) { return (p.r * 299) + (p.g * 587) + (p.b * 114); };
    CHECK(std::abs(light(middle) - light(face.at(32, 32))) < 255 * 1000 / 10);
    CHECK(steel.at(1, 1).a == 77);
}

TEST_CASE("clockFace: the hours in Roman numerals, XII upright under the rim") {
    constexpr u32 kSize = 200;
    const auto face = mm6r::ui::clockFace(grey(360, 300), {}, kSize);
    // The stem of the first I of XII, a little right of the middle.
    CHECK(face.at(102, 23).g + 20 < face.at(102, 36).g);
    CHECK(face.at(102, 23).g + 20 < face.at(102, 10).g);
}

TEST_CASE("clockFace: the engraving's medallion under the moon, the rest plain paper") {
    // A light engraving with a dark disc where TIME_BG has its round one and
    // its left part dark.
    mm6r::core::Image engraving(360, 300);
    for (u32 y = 0; y < 300; ++y) {
        for (u32 x = 0; x < 360; ++x) {
            const float dx = static_cast<float>(x) + 0.5f - 257.0f;
            const float dy = static_cast<float>(y) + 0.5f - 215.0f;
            const mm6r::u8 v = std::hypot(dx, dy) < 40.0f || x < 120 ? 30 : 220;
            engraving.at(x, y) = {.r = v, .g = v, .b = v, .a = 255};
        }
    }
    constexpr u32 kSize = 200;
    const auto face = mm6r::ui::clockFace(engraving, {}, kSize);
    const auto r = static_cast<float>(kSize) / 2.0f;
    const auto at = [&](float x, float y) {
        return static_cast<int>(face.at(static_cast<u32>(r + (x * r)), static_cast<u32>(r + (y * r))).g);
    };
    const float moon = -mm6r::ui::kClockMoonAbove;
    CHECK(at(0.0f, moon) < 100);                              // the disc, under the moon
    CHECK(at(mm6r::ui::kClockMoonRadius * 0.9f, moon) < 100); // the disc to the moon's edge
    CHECK(at(mm6r::ui::kClockMoonRadius * 1.3f, moon) > 150); // beside the disc, in the medallion
    // Past the medallion the same paper everywhere, none of the engraving.
    CHECK(std::abs(at(-0.6f, 0.3f) - at(0.4f, 0.4f)) < 25);
    CHECK(std::abs(at(0.0f, 0.5f) - at(0.4f, 0.4f)) < 25);
}

TEST_CASE("clockFace: the strokes engraved on the paper") {
    const std::vector<mm6r::ui::ClockStroke> strokes{{.from = {-0.8f, 0.3f}, .to = {0.8f, 0.3f}}};
    constexpr u32 kSize = 200;
    const auto plain = mm6r::ui::clockFace(grey(360, 300), {}, kSize);
    const auto engraved = mm6r::ui::clockFace(grey(360, 300), strokes, kSize);
    CHECK(engraved.at(100, 130).g + 10 < plain.at(100, 130).g); // on the stroke
    CHECK(engraved.at(100, 140).g == plain.at(100, 140).g);     // beside it
    CHECK(engraved.at(15, 130).g == plain.at(15, 130).g);       // past its end
}

TEST_CASE("parseClockStrokes reads the strokes and refuses what cannot be drawn") {
    const auto strokes = mm6r::ui::parseClockStrokes(R"({"strokes": [[-0.5, 0.1, 0.5, 0.2]]})", "s.json");
    REQUIRE(strokes);
    REQUIRE(strokes.value().size() == 1);
    CHECK(strokes.value()[0].from.x == doctest::Approx(-0.5f));
    CHECK(strokes.value()[0].to.y == doctest::Approx(0.2f));
    CHECK_FALSE(mm6r::ui::parseClockStrokes("{", "s.json"));
    CHECK_FALSE(mm6r::ui::parseClockStrokes(R"({"strokes": [[0, 0, 0]]})", "s.json"));
    CHECK_FALSE(mm6r::ui::parseClockStrokes(R"({"strokes": [[0.1, 0.1, 0.1, 0.1]]})", "s.json"));
    CHECK_FALSE(mm6r::ui::parseClockStrokes(R"({"strokes": [[0, 0, 3, 0]]})", "s.json"));
}

TEST_CASE("romanNumeral: the hours as clocks write them") {
    CHECK(mm6r::ui::romanNumeral(1) == "I");
    CHECK(mm6r::ui::romanNumeral(4) == "IV");
    CHECK(mm6r::ui::romanNumeral(9) == "IX");
    CHECK(mm6r::ui::romanNumeral(12) == "XII");
    CHECK(mm6r::ui::romanNumeral(1165) == "MCLXV");
}

TEST_CASE("scriptText: the text's ink scaled to the height asked") {
    const auto text = mm6r::ui::scriptText(blockFont(), "1", 8.0f, {.r = 80, .g = 40, .b = 20, .a = 255});
    CHECK(text.height() == 8);
    CHECK(text.width() == 4);
    CHECK(text.at(1, 4).a == 255);
    CHECK(text.at(1, 4).r == 80);
}

TEST_CASE("scriptText: scaled up, its outline runs smoothly between the font's pixels, no steps") {
    // The 2 x 4 block four times as large: its corners cut off, its middle ink.
    const auto text = mm6r::ui::scriptText(blockFont(), "1", 16.0f, {.r = 80, .g = 40, .b = 20, .a = 255});
    REQUIRE(text.width() == 8);
    CHECK(text.at(0, 0).a < 128);
    CHECK(text.at(7, 15).a < 128);
    CHECK(text.at(4, 8).a == 255);
    CHECK(text.at(0, 8).a > 96); // along its side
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
    CHECK(thin.at(1, 2).a < 64);
    CHECK(bold.at(1, 2).a > 160);
    CHECK(bold.at(2, 2).a < 64);
}

TEST_CASE("handCover: the hand pointing to twelve, nothing opposite") {
    constexpr u32 kSize = 100;
    // A bar 4 pixels wide running 16 up from its hub to the top edge and 4
    // down past it, the hub 10 above the bottom edge (half the width), and a
    // nub on its left near the tip; shown twice as large.
    mm6r::core::Image silhouette(20, 26);
    const auto fill = [&silhouette](u32 x0, u32 x1, u32 y0, u32 y1) {
        for (u32 y = y0; y < y1; ++y) {
            for (u32 x = x0; x < x1; ++x) {
                silhouette.at(x, y) = {.r = 255, .g = 255, .b = 255, .a = 255};
            }
        }
    };
    fill(8, 12, 0, 20);
    fill(4, 8, 3, 6);
    const auto hand = mm6r::ui::handCover(kSize, silhouette, 32.0f);
    REQUIRE(hand.width() == kSize);
    CHECK(hand.at(50, 35).a > 200); // along it, on the shaft
    CHECK(hand.at(50, 20).a > 200); // near its tip
    CHECK(hand.at(50, 15).a < 40);  // past its tip
    CHECK(hand.at(20, 50).a < 40);  // across from it, far off
    CHECK(hand.at(50, 95).a < 40);  // past its tail
    CHECK(hand.at(40, 27).a > 200); // the nub on its left
    CHECK(hand.at(60, 27).a < 40);  // nothing on its right
}

TEST_CASE("circleCut: a picture stretched and cut round") {
    const auto cut = mm6r::ui::circleCut(grey(10, 20), 32);
    REQUIRE(cut.width() == 32);
    CHECK(cut.at(0, 0).a == 0);
    CHECK(cut.at(16, 16).a == 255);
    CHECK(cut.at(16, 16).r == 128);
}
