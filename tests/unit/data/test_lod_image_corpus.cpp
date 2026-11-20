// Corpus test: every image and palette of bitmaps.lod and icons.lod decodes.
// Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_image.h"
#include "mm6r/data/lod_inventory.h"
#include "mm6r/data/lod_sprite.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <format>
#include <string>

#include "support/data_path.h"

using mm6r::data::LodArchive;
using mm6r::data::LodEntryKind;

TEST_CASE("data: every image and palette decodes" * doctest::skip(!mm6r::test::hasData())) {
    struct Expectation {
        const char* file;
        std::size_t levels;
    };
    for (const Expectation expected :
         {Expectation{.file = "BITMAPS.LOD", .levels = 4}, Expectation{.file = "icons.lod", .levels = 1}}) {
        const auto archive = LodArchive::open(*mm6r::test::dataPath() / "data" / expected.file);
        REQUIRE(archive.ok());
        int images = 0;
        int palettes = 0;
        for (const auto& info : mm6r::data::describeEntries(archive.value(), expected.file)) {
            CAPTURE(info.name);
            const auto bytes = archive.value().data(*archive.value().find(info.name));
            if (info.kind == LodEntryKind::Image) {
                const auto image = mm6r::data::decodeLodImage(bytes, info.name);
                if (!image) {
                    FAIL(image.error().message, " ", image.error().context);
                }
                CHECK(image.value().levels.size() == expected.levels);
                CHECK(mm6r::data::toImage(image.value()).width() == info.width);
                ++images;
            } else if (info.kind == LodEntryKind::Palette) {
                CHECK(mm6r::data::decodeLodPalette(bytes, info.name).ok());
                ++palettes;
            }
        }
        MESSAGE(std::string(expected.file), ": ", images, " images, ", palettes, " palettes");
        CHECK(images > 0);
    }
}

TEST_CASE("data: every sprite decodes and has its palette" * doctest::skip(!mm6r::test::hasData())) {
    const auto sprites = LodArchive::open(*mm6r::test::dataPath() / "data" / "SPRITES.LOD");
    const auto bitmaps = LodArchive::open(*mm6r::test::dataPath() / "data" / "BITMAPS.LOD");
    REQUIRE(sprites.ok());
    REQUIRE(bitmaps.ok());
    int count = 0;
    for (const auto& entry : sprites.value().entries()) {
        CAPTURE(entry.name);
        const auto sprite = mm6r::data::decodeLodSprite(sprites.value().data(entry), entry.name);
        if (!sprite) {
            FAIL(sprite.error().message, " ", sprite.error().context);
        }
        const std::string paletteName = std::format("pal{:03}", sprite.value().paletteId);
        CHECK(bitmaps.value().find(paletteName) != nullptr);
        ++count;
    }
    MESSAGE(count, " sprites");
}
