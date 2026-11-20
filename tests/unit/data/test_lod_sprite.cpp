#include "mm6r/data/lod_sprite.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

#include "support/lod_builder.h"

using mm6r::core::Rgba8;
using mm6r::data::decodeLodSprite;
using mm6r::data::Palette;
using mm6r::data::toImage;
using mm6r::test::LodBuilder;
using Span = LodBuilder::SpriteSpan;

namespace {

// 5x3 sprite: row 0 spans x = 1..3, row 1 is empty, row 2 spans x = 0..4.
const std::vector<Span> kRows = {{.begin = 1, .end = 3}, {.begin = -1, .end = -1}, {.begin = 0, .end = 4}};

Palette greyPalette() {
    Palette palette{};
    for (std::size_t i = 0; i < palette.size(); ++i) {
        const auto v = static_cast<std::uint8_t>(i);
        palette[i] = Rgba8{.r = v, .g = v, .b = v, .a = 255};
    }
    return palette;
}

} // namespace

TEST_CASE("decodeLodSprite fills spans and leaves the rest transparent") {
    const auto sprite = decodeLodSprite(LodBuilder::spriteEntry("goblin", 5, kRows, 3, true), "goblin");
    REQUIRE(sprite.ok());
    const auto& value = sprite.value();
    CHECK(value.width == 5);
    CHECK(value.height == 3);
    CHECK(value.paletteId == 3);
    CHECK(value.unknown18 == 5);
    CHECK(value.unknown1A == 0xFFFF);
    REQUIRE(value.indices.size() == 15);

    CHECK(value.opaque[0] == 0);
    CHECK(value.opaque[1] == 1);
    CHECK(value.indices[2] == 2);
    CHECK(value.opaque[4] == 0);
    for (std::size_t x = 0; x < 5; ++x) {
        CHECK(value.opaque[5 + x] == 0); // empty row
    }
    CHECK(value.indices[10 + 4] == 24);
    CHECK(value.opaque[10 + 4] == 1);
}

TEST_CASE("decodeLodSprite reads stored data") {
    const auto sprite =
        decodeLodSprite(LodBuilder::spriteEntry("stored", 3, {{.begin = 0, .end = 2}}, 3), "stored");
    REQUIRE(sprite.ok());
    CHECK(sprite.value().indices[2] == 2);
}

TEST_CASE("decodeLodSprite rejects spans outside the sprite or the data") {
    // Span end 3 is past the width 3.
    CHECK_FALSE(
        decodeLodSprite(LodBuilder::spriteEntry("wide", 3, {{.begin = 1, .end = 3}}, 3), "wide").ok());

    auto entry = LodBuilder::spriteEntry("offset", 4, {{.begin = 0, .end = 3}}, 3);
    LodBuilder::write32(entry, 32 + 4, 2); // span offset past the data
    CHECK_FALSE(decodeLodSprite(entry, "offset").ok());

    CHECK_FALSE(decodeLodSprite(std::vector<std::byte>(20), "short").ok());
}

TEST_CASE("toImage of a sprite uses the palette and the span mask") {
    const auto sprite = decodeLodSprite(LodBuilder::spriteEntry("goblin", 5, kRows, 3, true), "goblin");
    REQUIRE(sprite.ok());
    const auto image = toImage(sprite.value(), greyPalette());
    CHECK(image.width() == 5);
    CHECK(image.height() == 3);
    CHECK(image.at(0, 0).a == 0);
    CHECK(image.at(2, 0) == Rgba8{.r = 2, .g = 2, .b = 2, .a = 255});
    CHECK(image.at(4, 2) == Rgba8{.r = 24, .g = 24, .b = 24, .a = 255});
    CHECK(image.at(2, 1).a == 0);
}

TEST_CASE("toImage of a sprite makes index 0 inside a span transparent") {
    // Row 0 spans x = 0..2; its pixel values are 0, 1, 2.
    const auto sprite =
        decodeLodSprite(LodBuilder::spriteEntry("keyed", 3, {{.begin = 0, .end = 2}}, 3), "keyed");
    REQUIRE(sprite.ok());
    REQUIRE(sprite.value().opaque[0] == 1);
    const auto image = toImage(sprite.value(), greyPalette());
    CHECK(image.at(0, 0).a == 0);
    CHECK(image.at(1, 0).a == 255);
}
