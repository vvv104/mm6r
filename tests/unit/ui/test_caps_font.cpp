#include "mm6r/assets/asset_catalog.h"
#include "mm6r/ui/caps_font.h"
#include "mm6r/ui/layout.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

#include "support/data_path.h"

using mm6r::core::Image;
using mm6r::ui::CapsFont;
using mm6r::ui::liftLetter;

namespace {

constexpr mm6r::core::Rgba8 kStone{.r = 150, .g = 150, .b = 150, .a = 255};
constexpr mm6r::core::Rgba8 kGold{.r = 220, .g = 180, .b = 60, .a = 255};
constexpr mm6r::core::Rgba8 kPale{.r = 180, .g = 165, .b = 140, .a = 255}; // 40 from grey
constexpr mm6r::core::Rgba8 kShadow{.r = 40, .g = 40, .b = 40, .a = 255};

// Stone 20 x 12 with letters of gold: a column 2 wide at x 1 to 2, rows 0 to
// 5, a pale pixel under it, its shadow right of it; a bar at x 6 to 9 of
// rows 0 to 3; a speck at x 12 (a neighbour's bit).
Image stone() {
    Image image(20, 12);
    for (auto& pixel : image.pixels()) {
        pixel = kStone;
    }
    for (unsigned y = 0; y < 6; ++y) {
        image.at(1, y) = kGold;
        image.at(2, y) = kGold;
        image.at(3, y) = kShadow;
    }
    image.at(1, 6) = kPale;
    image.at(3, 6) = kShadow;
    for (unsigned y = 0; y < 4; ++y) {
        for (unsigned x = 6; x < 10; ++x) {
            image.at(x, y) = kGold;
        }
    }
    image.at(12, 3) = kGold;
    return image;
}

// A small A (the bar), a big A (the column, 7 down to its baseline) and a B of two pieces.
constexpr const char* kFont = R"({
  "space": 5, "gap": 2,
  "glyphs": {
    "A": [{"image": "stone", "crop": [6, 0, 4, 4]}],
    "B": [{"image": "stone", "crop": [6, 0, 4, 4]}, {"image": "stone", "crop": [1, 0, 2, 4], "at": [4, 0]}]
  },
  "bigGlyphs": {
    "A": [{"image": "stone", "crop": [0, 0, 4, 7]}]
  }
})";

CapsFont font() {
    auto parsed = CapsFont::parse(kFont, "caps.json");
    REQUIRE(parsed.ok());
    auto caps = std::move(parsed).value();
    const auto picture = stone();
    caps.prepare([&](const std::string& name) {
        return name == "stone" ? std::optional<Image>(picture) : std::nullopt;
    });
    return caps;
}

} // namespace

TEST_CASE("CapsFont: reads its letters and tells what it covers") {
    const auto caps = font();
    CHECK(caps.lineHeight() == 7);
    CHECK(caps.covers("ab"));
    CHECK(caps.covers("Ba a"));
    CHECK_FALSE(caps.covers("abc"));
    CHECK_FALSE(caps.covers(""));
    CHECK(caps.picture('b', false) != nullptr);
    CHECK(caps.picture('c', false) == nullptr);
    CHECK_FALSE(CapsFont::parse("{", "caps.json").ok());
    CHECK_FALSE(CapsFont::parse(R"({"glyphs": {"AB": []}})", "caps.json").ok());
    CHECK_FALSE(CapsFont::parse(R"({"glyphs": {"A": [{"crop": [0, 0, 1, 1]}]}})", "caps.json").ok());
    // A letter whose picture is missing is not covered.
    auto parsed = CapsFont::parse(kFont, "caps.json");
    REQUIRE(parsed.ok());
    parsed.value().prepare([](const std::string&) { return std::optional<Image>(); });
    CHECK_FALSE(parsed.value().covers("a"));
}

TEST_CASE("CapsFont: a word starts big, the rest small on the baseline, even gaps between their gold") {
    const auto caps = font();
    const auto set = caps.layout("aa b");
    REQUIRE(set.size() == 3);
    // The big A: a clear column first, the column's gold at 2 of its picture, so the picture
    // at -2, its clear row above the line.
    CHECK(set[0].big);
    CHECK(set[0].x == doctest::Approx(-2.0f));
    CHECK(set[0].y == doctest::Approx(-1.0f));
    CHECK(set[0].width == doctest::Approx(7.0f)); // its crop, one clear before and two for the dark edge
    CHECK(set[0].height == doctest::Approx(10.0f));
    CHECK(caps.picture('a', true)->at(0, 1).a == 0);
    CHECK(caps.picture('a', true)->at(2, 0).a == 0);
    CHECK(caps.picture('a', true)->at(2, 1).a == 255);
    // Its gold 2 wide, then the gap: the small A's gold at 4, down on the baseline.
    CHECK_FALSE(set[1].big);
    CHECK(set[1].x == doctest::Approx(3.0f));
    CHECK(set[1].y == doctest::Approx(2.0f));
    // Its gold 4 to 7, then a space of 5: the B's gold at 13, its picture at 12; no big B, so the small one.
    CHECK(set[2].letter == 'B');
    CHECK_FALSE(set[2].big);
    CHECK(set[2].x == doctest::Approx(12.0f));
    // B's gold: the bar (0 to 3) and the column beside it (4 to 5).
    CHECK(caps.width("aa b") == doctest::Approx(19.0f));
    CHECK(caps.layout("ac").empty());
}

TEST_CASE(
    "liftLetter: its own gold kept, grown into the pale, its dark edge, the stone and a neighbour clear") {
    const auto picture = stone();
    const auto lifted = liftLetter(picture, {0, 0, 4, 7});
    REQUIRE(lifted.image.width() == 6);
    REQUIRE(lifted.image.height() == 9);
    CHECK(lifted.left == 1);
    CHECK(lifted.right == 2);
    CHECK(lifted.image.at(1, 0).a == 255);
    CHECK(lifted.image.at(1, 0).r == kGold.r);
    CHECK(lifted.image.at(1, 6).a == 255); // the pale pixel joined to the gold
    CHECK(lifted.image.at(0, 0).a == 0);   // stone
    CHECK(lifted.image.at(3, 2).a == 255); // the shadow right of it, as it is
    CHECK(lifted.image.at(3, 2).r == kShadow.r);
    // A neighbour's speck at the side of a crop is left out.
    const auto bar = liftLetter(picture, {6, 0, 7, 4});
    CHECK(bar.left == 0);
    CHECK(bar.right == 3);
    CHECK(bar.image.at(6, 3).a == 0);
    CHECK(liftLetter(picture, {14, 6, 3, 3}).image.empty()); // no gold
    CHECK(liftLetter(picture, {18, 0, 4, 4}).image.empty()); // past the picture
}

TEST_CASE("ui/caps.json's letters are cut out of the player's pictures" *
          doctest::skip(!mm6r::test::hasData())) {
    std::ifstream in(MM6R_UI_DIR "/caps.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    auto caps = CapsFont::parse(text, "caps.json");
    REQUIRE(caps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    caps.value().prepare([&](const std::string& name) -> std::optional<Image> {
        auto found = catalog.value().icon(name, false);
        return found ? std::optional<Image>(std::move(found).value()) : std::nullopt;
    });
    CHECK(caps.value().lineHeight() == 12);
    // The settings window's labels on its stone (lang/en.json).
    for (const auto* label : {"Video", "Audio", "Controls", "Enhanced", "Full screen", "Frame rate", "Modern",
                              "Classic", "Return", "Save"}) {
        CAPTURE(label);
        CHECK(caps.value().covers(label));
        for (const auto& letter : caps.value().layout(label)) {
            CAPTURE(letter.letter);
            const auto* picture = caps.value().picture(letter.letter, letter.big);
            REQUIRE(picture != nullptr);
            // Gold in it, and no marble: whatever is seen of it is gold or the print's dark edge,
            // the warm marble round its strokes clear.
            int gold = 0;
            int marble = 0;
            for (const auto& pixel : picture->pixels()) {
                const int most = std::max({pixel.r, pixel.g, pixel.b});
                const int least = std::min({pixel.r, pixel.g, pixel.b});
                gold += pixel.a == 255 && most - least > 32 ? 1 : 0;
                marble +=
                    pixel.a > 0 && most - least <= 32 && (pixel.r + pixel.g + pixel.b) / 3 >= 80 ? 1 : 0;
            }
            CHECK(gold > 4);
            CHECK(marble == 0);
        }
    }
    // Big where the original paints them big; the F made of the big R and T.
    const auto set = caps.value().layout("Full Video");
    REQUIRE(set.size() == 9);
    CHECK(set[0].big);
    CHECK_FALSE(set[1].big);
    CHECK(set[4].big);
}

TEST_CASE("A layout's label asks for the small capitals") {
    const auto node =
        mm6r::ui::parseLayout(R"({"type": "label", "text": "Save", "caps": true})", "test.json");
    REQUIRE(node.ok());
    CHECK(node.value().caps);
    const auto plain = mm6r::ui::parseLayout(R"({"type": "label", "text": "Save"})", "test.json");
    REQUIRE(plain.ok());
    CHECK_FALSE(plain.value().caps);
}
