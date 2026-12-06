#include "mm6r/data/lod_image.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <vector>

#include "support/lod_builder.h"
#include "support/zlib_util.h"

using mm6r::core::Rgba8;
using mm6r::data::decodeLodImage;
using mm6r::data::decodeLodPalette;
using mm6r::data::toImage;
using mm6r::test::LodBuilder;

namespace {

// Palette where colour i is (i, 255 - i, i / 2).
std::vector<std::byte> rampPalette() {
    std::vector<std::byte> palette;
    for (int i = 0; i < 256; ++i) {
        palette.push_back(static_cast<std::byte>(i));
        palette.push_back(static_cast<std::byte>(255 - i));
        palette.push_back(static_cast<std::byte>(i / 2));
    }
    return palette;
}

// Image entry with `levels` mip levels; pixel value = (x + y) of the level,
// plus 100 * level so levels differ.
std::vector<std::byte> imageEntry(std::uint16_t width, std::uint16_t height, int levels, bool packed,
                                  std::uint16_t paletteId = 7, std::uint32_t flags = 0x12) {
    std::vector<std::byte> pixels;
    for (int level = 0; level < levels; ++level) {
        const int w = width >> level;
        const int h = height >> level;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                pixels.push_back(static_cast<std::byte>(x + y + (100 * level)));
            }
        }
    }
    const std::vector<std::byte> data = packed ? mm6r::test::deflate(pixels) : pixels;
    auto entry =
        LodBuilder::headerEntry("tex", std::uint32_t{width} * height, static_cast<std::uint32_t>(data.size()),
                                width, height, packed ? static_cast<std::uint32_t>(pixels.size()) : 0, 0);
    LodBuilder::write16(entry, 36, paletteId);
    LodBuilder::write32(entry, 44, flags);
    entry.insert(entry.end(), data.begin(), data.end());
    const auto palette = rampPalette();
    entry.insert(entry.end(), palette.begin(), palette.end());
    return entry;
}

} // namespace

TEST_CASE("decodeLodImage reads a packed texture with four mip levels") {
    const auto image = decodeLodImage(imageEntry(16, 8, 4, true), "tex");
    REQUIRE(image.ok());
    const auto& value = image.value();
    CHECK(value.width == 16);
    CHECK(value.height == 8);
    CHECK(value.paletteId == 7);
    CHECK(value.flags == 0x12);
    REQUIRE(value.levels.size() == 4);
    CHECK(value.levels[0].size() == 16 * 8);
    CHECK(value.levels[3].size() == 2 * 1);
    CHECK(value.levels[0][3 + (2 * 16)] == 5);
    CHECK(value.levels[1][0] == 100);
    CHECK(value.palette[10] == Rgba8{10, 245, 5, 255});
}

TEST_CASE("decodeLodImage reads a stored icon with one level") {
    const auto image = decodeLodImage(imageEntry(5, 3, 1, false, 0, 0), "icon");
    REQUIRE(image.ok());
    REQUIRE(image.value().levels.size() == 1);
    CHECK(image.value().levels[0].size() == 15);
    CHECK(image.value().levels[0][14] == 6);
}

TEST_CASE("decodeLodImage rejects data that is not a whole set of levels") {
    auto entry = imageEntry(8, 8, 1, false);
    // Claim a 7x8 image: 64 bytes of data do not split into its levels.
    LodBuilder::write32(entry, 16, 7 * 8);
    LodBuilder::write16(entry, 24, 7);
    CHECK_FALSE(decodeLodImage(entry, "bad").ok());
}

TEST_CASE("decodeLodImage rejects files, truncated entries and a missing palette") {
    CHECK_FALSE(decodeLodImage(LodBuilder::fileEntry("Class.txt", 4, 0), "file").ok());
    CHECK_FALSE(decodeLodImage(std::vector<std::byte>(20), "short").ok());

    auto entry = imageEntry(4, 4, 1, false);
    entry.resize(entry.size() - 10); // cut into the palette
    CHECK_FALSE(decodeLodImage(entry, "cut").ok());
}

TEST_CASE("decodeLodPalette reads a pal entry") {
    auto entry = LodBuilder::paletteEntry("pal004");
    const auto ramp = rampPalette();
    std::ranges::copy(ramp, entry.begin() + 48);
    const auto palette = decodeLodPalette(entry, "pal004");
    REQUIRE(palette.ok());
    CHECK(palette.value()[0] == Rgba8{0, 255, 0, 255});
    CHECK(palette.value()[255] == Rgba8{255, 0, 127, 255});
    CHECK_FALSE(decodeLodPalette(std::vector<std::byte>(100), "short").ok());
}

TEST_CASE("toImage makes index 0 transparent for colour-keyed images only") {
    const auto keyed = decodeLodImage(imageEntry(4, 2, 1, false, 0, mm6r::data::kLodImageColorKey), "item");
    REQUIRE(keyed.ok());
    const auto rgba = toImage(keyed.value());
    CHECK(rgba.at(0, 0).a == 0); // index 0
    CHECK(rgba.at(0, 0).r > 0);  // not the key's own colour (0, 255, 0): the picture's beside it
    CHECK(rgba.at(1, 0) == Rgba8{1, 254, 0, 255});

    const auto opaque = decodeLodImage(imageEntry(4, 2, 1, false, 0, 0x10), "button");
    REQUIRE(opaque.ok());
    CHECK(toImage(opaque.value()).at(0, 0) == Rgba8{0, 255, 0, 255});
    // Asked for, index 0 is transparent whatever the flags say.
    CHECK(toImage(opaque.value(), 0, mm6r::data::ColorKey::Index0).at(0, 0).a == 0);
    CHECK(toImage(opaque.value(), 0, mm6r::data::ColorKey::Index0).at(1, 0).a == 255);
}

TEST_CASE("toImage makes the key's cyan transparent at any index of a keyed image") {
    auto keyed = decodeLodImage(imageEntry(4, 2, 1, false, 0, mm6r::data::kLodImageColorKey), "newglas1");
    REQUIRE(keyed.ok());
    keyed.value().palette[1] = Rgba8{0, 255, 255, 255};
    keyed.value().palette[2] = Rgba8{0, 252, 252, 255};
    keyed.value().palette[3] = Rgba8{8, 255, 255, 255};
    const auto rgba = toImage(keyed.value());
    CHECK(rgba.at(1, 0).a == 0);
    CHECK(rgba.at(2, 0).a == 0);
    CHECK(rgba.at(3, 0).a == 255); // some red: not the key
    auto plain = decodeLodImage(imageEntry(4, 2, 1, false, 0, 0x10), "button");
    REQUIRE(plain.ok());
    plain.value().palette[1] = Rgba8{0, 255, 255, 255};
    CHECK(toImage(plain.value()).at(1, 0).a == 255); // not keyed
}

TEST_CASE("toImage maps indices through the palette") {
    const auto image = decodeLodImage(imageEntry(16, 8, 4, true), "tex");
    REQUIRE(image.ok());

    const auto level0 = toImage(image.value());
    CHECK(level0.width() == 16);
    CHECK(level0.height() == 8);
    CHECK(level0.at(3, 2) == Rgba8{5, 250, 2, 255});

    const auto level2 = toImage(image.value(), 2);
    CHECK(level2.width() == 4);
    CHECK(level2.height() == 2);
    CHECK(level2.at(1, 1) == Rgba8{202, 53, 101, 255});

    CHECK(toImage(image.value(), 9).empty());
}
