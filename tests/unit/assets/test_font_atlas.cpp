#include "mm6r/assets/font_atlas.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string_view>
#include <vector>

using mm6r::assets::FontAtlas;

namespace {

void putI32(std::vector<std::byte>& out, std::size_t at, std::int32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        out[at + i] = static_cast<std::byte>((static_cast<std::uint32_t>(value) >> (8U * i)) & 0xFFU);
    }
}

// A font of ' ', 'A' and 'B', 2 pixels high: ' ' 2 clear pixels of space;
// 'A' 1 wide (ink over shadow) after a pixel of space; 'B' 2 wide, ink on
// its first row, with a pixel of space after.
mm6r::data::Font tinyFont() {
    std::vector<std::byte> out(0x1020 + 6, std::byte{0});
    out[0] = std::byte{' '};
    out[1] = std::byte{'B'};
    out[5] = std::byte{2};
    putI32(out, 0x20 + (' ' * 12), 2);
    putI32(out, 0x20 + ('A' * 12), 1);
    putI32(out, 0x20 + ('A' * 12) + 4, 1);
    putI32(out, 0x20 + ('B' * 12) + 4, 2);
    putI32(out, 0x20 + ('B' * 12) + 8, 1);
    putI32(out, 0xC20 + ('A' * 4), 0);
    putI32(out, 0xC20 + ('B' * 4), 2);
    out[0x1020] = std::byte{255};
    out[0x1021] = std::byte{1};
    out[0x1022] = std::byte{255};
    out[0x1023] = std::byte{255};
    return mm6r::data::Font::parse(out, "tiny.fnt").value();
}

} // namespace

TEST_CASE("FontAtlas puts the glyphs side by side: the letter white, the shadow black") {
    const auto atlas = FontAtlas::build(tinyFont());
    CHECK(atlas.height() == 2);
    // A clear column, 'A' (1), a clear column, 'B' (2), a clear column.
    REQUIRE(atlas.image().width() == 6);
    REQUIRE(atlas.image().height() == 2);
    CHECK(atlas.image().at(0, 0).a == 0);
    CHECK(atlas.image().at(1, 0) == mm6r::core::Rgba8{.r = 255, .g = 255, .b = 255, .a = 255});
    CHECK(atlas.image().at(1, 1) == mm6r::core::Rgba8{.r = 0, .g = 0, .b = 0, .a = 255});
    CHECK(atlas.image().at(3, 0).a == 255);
    CHECK(atlas.image().at(3, 1).a == 0);
}

TEST_CASE("FontAtlas lays a line out at a scale") {
    const auto atlas = FontAtlas::build(tinyFont());
    CHECK(atlas.width("AB", 1.0f) == doctest::Approx(1 + 1 + 2 + 1));
    CHECK(atlas.width("AB", 2.0f) == doctest::Approx(10.0f));
    // As the exe measures: without A's space before and B's after.
    CHECK(atlas.edgeWidth("AB", 1.0f) == doctest::Approx(1 + 2));
    CHECK(atlas.edgeWidth("AB", 2.0f) == doctest::Approx(6.0f));
    CHECK(atlas.edgeWidth("", 2.0f) == doctest::Approx(0.0f));
    const auto quads = atlas.layout("A B", {10.0f, 20.0f}, 2.0f);
    REQUIRE(quads.size() == 2); // the space has no pixels
    CHECK(quads[0].position.x == doctest::Approx(12.0f));
    CHECK(quads[0].position.y == doctest::Approx(20.0f));
    CHECK(quads[0].size.x == doctest::Approx(2.0f));
    CHECK(quads[0].size.y == doctest::Approx(4.0f));
    CHECK(quads[0].uvMin.x == doctest::Approx(1.0f / 6.0f));
    CHECK(quads[0].uvMax.x == doctest::Approx(2.0f / 6.0f));
    CHECK(quads[1].position.x == doctest::Approx(12.0f + 2.0f + 4.0f));
}

TEST_CASE("FontAtlas wraps text at spaces") {
    const auto atlas = FontAtlas::build(tinyFont());
    // "AB" is 5 pixels wide, "AB AB" 12.
    CHECK(atlas.wrap("AB AB AB", 12.0f, 1.0f) == std::vector<std::string_view>{"AB AB", "AB"});
    CHECK(atlas.wrap("AB AB", 4.0f, 1.0f) == std::vector<std::string_view>{"AB", "AB"});
    CHECK(atlas.wrap("", 4.0f, 1.0f).empty());
}

TEST_CASE("FontAtlas starts a new line at a line break, an empty one too") {
    const auto atlas = FontAtlas::build(tinyFont());
    CHECK(atlas.wrap("AB\nAB", 100.0f, 1.0f) == std::vector<std::string_view>{"AB", "AB"});
    CHECK(atlas.wrap("AB AB AB\nAB", 12.0f, 1.0f) == std::vector<std::string_view>{"AB AB", "AB", "AB"});
    CHECK(atlas.wrap("AB\n\nAB", 100.0f, 1.0f) == std::vector<std::string_view>{"AB", "", "AB"});
}
