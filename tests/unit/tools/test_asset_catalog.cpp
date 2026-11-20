#include "mm6r/tools/asset_catalog.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "support/lod_builder.h"
#include "support/temp_dir.h"

using mm6r::core::Rgba8;
using mm6r::test::LodBuilder;
using mm6r::test::TempDir;
using mm6r::tools::AssetCatalog;
using Kind = AssetCatalog::Kind;

namespace {

// Uncompressed 1-level image whose pixels are all `index`, with a grey
// palette.
std::vector<std::byte> image(std::string_view name, std::uint16_t width, std::uint16_t height,
                             std::uint8_t index) {
    const std::uint32_t size = std::uint32_t{width} * height;
    auto entry = LodBuilder::headerEntry(name, size, size, width, height, 0, 0);
    entry.insert(entry.end(), size, static_cast<std::byte>(index));
    for (int i = 0; i < 256; ++i) {
        entry.insert(entry.end(), 3, static_cast<std::byte>(i));
    }
    return entry;
}

// Palette whose colour 10 is `color`, every other colour black.
std::vector<std::byte> palette(std::string_view name, Rgba8 color) {
    auto entry = LodBuilder::paletteEntry(name);
    entry[48 + 30] = static_cast<std::byte>(color.r);
    entry[48 + 31] = static_cast<std::byte>(color.g);
    entry[48 + 32] = static_cast<std::byte>(color.b);
    return entry;
}

// dsft.bin with one group "gobsta" of two frames (times 2, 3), stored as an
// icons.lod file entry.
std::vector<std::byte> frameTable() {
    std::vector<std::byte> table(8 + (2 * 56) + 2);
    LodBuilder::write32(table, 0, 2);
    LodBuilder::write32(table, 4, 1);
    const std::string_view group = "gobsta";
    for (std::size_t i = 0; i < group.size(); ++i) {
        table[8 + i] = static_cast<std::byte>(group[i]);
    }
    for (std::size_t f = 0; f < 2; ++f) {
        const std::size_t at = 8 + (56 * f);
        table[at + 12] = static_cast<std::byte>('g');
        table[at + 13] = static_cast<std::byte>('o');
        table[at + 14] = static_cast<std::byte>('b');
        LodBuilder::write16(table, at + 44, f == 0 ? 0x0005 : 0x0010); // first + more; single image
        LodBuilder::write16(table, at + 48, 2);
        LodBuilder::write16(table, at + 52, static_cast<std::uint16_t>(2 + f));
    }
    LodBuilder::write16(table, 8 + (2 * 56), 0);
    auto entry = LodBuilder::headerEntry("dsft.bin", 0, static_cast<std::uint32_t>(table.size()), 0, 0, 0, 0);
    entry.insert(entry.end(), table.begin(), table.end());
    return entry;
}

// A game folder with three textures, two icons, a sprite and dsft.bin;
// archive names in mixed letter case as in the original (one directory:
// on a case-sensitive file system "DATA" and "data" would be two).
void writeGame(const TempDir& dir) {
    dir.write("Data/BITMAPS.LOD", LodBuilder("MMVI", "Bitmaps for MMVI.")
                                      .directory("bitmaps")
                                      .entry("wtrtyl", image("wtrtyl", 4, 4, 1))
                                      .entry("pal001", palette("pal001", {0, 0, 255, 0}))
                                      .entry("Bark", image("Bark", 8, 4, 2))
                                      .entry("pal002", palette("pal002", {255, 0, 0, 0}))
                                      .entry("cobble", image("cobble", 2, 2, 3))
                                      .build());
    dir.write("Data/icons.lod", LodBuilder("MMVI", "Icons for MMVI.")
                                    .directory("icons")
                                    .entry("quit", image("quit", 3, 2, 4))
                                    .entry("dsft.bin", frameTable())
                                    .entry("Class.txt", LodBuilder::fileEntry("Class.txt", 4, 0))
                                    .entry("BtnNew", image("BtnNew", 5, 1, 5))
                                    .build());
    dir.write("Data/Sprites.lod", LodBuilder("MMVI", "Sprites for MMVI.")
                                      .directory("sprites08")
                                      .entry("gob", LodBuilder::spriteEntry("gob", 2, {{0, 1}, {0, 1}}, 1))
                                      .build());
}

} // namespace

TEST_CASE("AssetCatalog lists textures, icons, sprites and animations") {
    const TempDir dir;
    writeGame(dir);
    const auto catalog = AssetCatalog::open(dir.path());
    if (!catalog) {
        FAIL(catalog.error().message, " ", catalog.error().context);
    }

    const auto textures = catalog.value().names(Kind::Texture);
    REQUIRE(textures.size() == 3);
    CHECK(textures[0] == "Bark");
    CHECK(textures[1] == "cobble");
    CHECK(textures[2] == "wtrtyl");

    const auto icons = catalog.value().names(Kind::Icon);
    REQUIRE(icons.size() == 2);
    CHECK(icons[0] == "BtnNew");
    CHECK(icons[1] == "quit");

    const auto sprites = catalog.value().names(Kind::Sprite);
    REQUIRE(sprites.size() == 1);
    CHECK(sprites[0] == "gob");
    CHECK(catalog.value().hasSprite("GOB"));
    CHECK_FALSE(catalog.value().hasSprite("gob0"));

    const auto animations = catalog.value().animations();
    REQUIRE(animations.size() == 1);
    const auto group = catalog.value().frames().group(animations[0]);
    REQUIRE(group.size() == 2);
    CHECK(group[0].group == "gobsta");
}

TEST_CASE("AssetCatalog decodes images and colours sprites by palette") {
    const TempDir dir;
    writeGame(dir);
    const auto catalog = AssetCatalog::open(dir.path());
    REQUIRE(catalog.ok());

    const auto bark = catalog.value().image(Kind::Texture, "bark");
    REQUIRE(bark.ok());
    CHECK(bark.value().width == 8);
    CHECK(bark.value().levels[0][0] == 2);
    CHECK(catalog.value().image(Kind::Icon, "BtnNew").ok());
    CHECK_FALSE(catalog.value().image(Kind::Icon, "missing").ok());

    // Row 1 of the sprite holds index 10.
    const auto own = catalog.value().sprite("gob");
    REQUIRE(own.ok());
    CHECK(own.value().at(0, 1) == Rgba8{0, 0, 255, 255});
    const auto recoloured = catalog.value().sprite("gob", 2);
    REQUIRE(recoloured.ok());
    CHECK(recoloured.value().at(0, 1) == Rgba8{255, 0, 0, 255});
    CHECK_FALSE(catalog.value().sprite("gob", 9).ok());
    CHECK_FALSE(catalog.value().sprite("nosuch").ok());
}

TEST_CASE("AssetCatalog fails without the archives") {
    const TempDir dir;
    CHECK_FALSE(AssetCatalog::open(dir.path()).ok());
}
