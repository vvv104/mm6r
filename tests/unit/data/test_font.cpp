#include "mm6r/data/font.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

#include "support/data_path.h"

using mm6r::data::Font;

namespace {

void putI32(std::vector<std::byte>& out, std::size_t at, std::int32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        out[at + i] = static_cast<std::byte>((static_cast<std::uint32_t>(value) >> (8U * i)) & 0xFFU);
    }
}

// A font of characters 'A'..'B', 2 pixels high: 'A' 1 wide (ink, shadow)
// with a pixel of space before, 'B' 2 wide (clear, ink, ink, clear).
std::vector<std::byte> tinyFont() {
    std::vector<std::byte> out(0x1020 + 6, std::byte{0});
    out[0] = std::byte{'A'};
    out[1] = std::byte{'B'};
    out[2] = std::byte{8};
    out[5] = std::byte{2};
    putI32(out, 0x20 + ('A' * 12), 1);
    putI32(out, 0x20 + ('A' * 12) + 4, 1);
    putI32(out, 0x20 + ('B' * 12) + 4, 2);
    putI32(out, 0x20 + ('B' * 12) + 8, 1);
    putI32(out, 0xC20 + ('A' * 4), 0);
    putI32(out, 0xC20 + ('B' * 4), 2);
    out[0x1020] = std::byte{255};
    out[0x1021] = std::byte{1};
    out[0x1023] = std::byte{255};
    out[0x1024] = std::byte{255};
    return out;
}

} // namespace

TEST_CASE("Font reads its height and the glyphs of its characters") {
    const auto font = Font::parse(tinyFont(), "tiny.fnt");
    REQUIRE(font.ok());
    CHECK(font.value().height() == 2);
    CHECK(font.value().first() == 'A');
    CHECK(font.value().last() == 'B');
    const auto a = font.value().glyph('A');
    CHECK(a.before == 1);
    CHECK(a.width == 1);
    REQUIRE(a.pixels.size() == 2);
    CHECK(a.pixels[0] == Font::kInk);
    CHECK(a.pixels[1] == Font::kShadow);
    const auto b = font.value().glyph('B');
    REQUIRE(b.pixels.size() == 4);
    CHECK(b.pixels[0] == Font::kClear);
    CHECK(b.pixels[1] == Font::kInk);
    CHECK(font.value().glyph('C').width == 0);
    CHECK(font.value().width("AB") == 1 + 1 + 2 + 1);
    const Font copy = font.value(); // the pixels go with the copy
    CHECK(copy.glyph('A').pixels[0] == Font::kInk);
}

TEST_CASE("Font names what is wrong") {
    CHECK_FALSE(Font::parse({}, "a.fnt").ok());
    auto broken = tinyFont();
    putI32(broken, 0xC20 + ('B' * 4), 100); // past the pixels
    CHECK_FALSE(Font::parse(broken, "b.fnt").ok());
}

TEST_CASE("data: the fonts of icons.lod parse" * doctest::skip(!mm6r::test::hasData())) {
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    std::size_t fonts = 0;
    for (const auto& entry : icons.value().entries()) {
        std::string name = entry.name;
        for (char& c : name) {
            c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        }
        if (!name.ends_with(".fnt")) {
            continue;
        }
        const auto bytes = mm6r::data::unpackDataFile(icons.value().data(entry), entry.name);
        REQUIRE_MESSAGE(bytes.ok(), entry.name);
        const auto font = Font::parse(bytes.value(), entry.name);
        // calig.fnt keeps its glyphs in another layout (03-data-formats.md).
        if (name == "calig.fnt") {
            CHECK_FALSE(font.ok());
            continue;
        }
        REQUIRE_MESSAGE(font.ok(), entry.name);
        CHECK(font.value().height() > 0);
        ++fonts;
        if (name == "arrus.fnt") {
            CHECK(font.value().height() == 19);
            CHECK(font.value().glyph('A').width == 12);
            CHECK(font.value().width("Exit Building") > 50);
        }
    }
    CHECK(fonts == 13);
}
