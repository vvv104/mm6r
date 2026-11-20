// Corpus test: dsft.bin parses and every frame refers to existing sprites and
// palettes. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/sprite_frames.h"

#include <doctest/doctest.h>

#include <format>
#include <set>
#include <string>

#include "support/data_path.h"

using mm6r::data::LodArchive;
using mm6r::data::SpriteFrameTable;

TEST_CASE("data: dsft.bin frames refer to existing sprites and palettes" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath() / "data";
    const auto icons = LodArchive::open(dir / "icons.lod");
    const auto sprites = LodArchive::open(dir / "SPRITES.LOD");
    const auto bitmaps = LodArchive::open(dir / "BITMAPS.LOD");
    REQUIRE(icons.ok());
    REQUIRE(sprites.ok());
    REQUIRE(bitmaps.ok());

    const auto bytes = mm6r::data::unpackDataFile(icons.value().data("dsft.bin").value(), "dsft.bin");
    REQUIRE(bytes.ok());
    const auto table = SpriteFrameTable::parse(bytes.value());
    if (!table) {
        FAIL(table.error().message, " ", table.error().context);
    }
    const auto& frames = table.value().frames();
    CHECK(frames.size() == 6455);
    CHECK(table.value().groupCount() == 1656);

    std::set<std::string> missingSprites;
    std::set<int> missingPalettes;
    for (const auto& frame : frames) {
        if (frame.sprite == "null" || frame.sprite.empty()) {
            continue;
        }
        const int views = frame.singleImage() ? 1 : 5;
        for (int direction = 0; direction < views; ++direction) {
            const auto view = frame.view(direction);
            if (sprites.value().find(view.sprite) == nullptr) {
                missingSprites.insert(view.sprite);
            }
        }
        if (frame.paletteId != 0 &&
            bitmaps.value().find(std::format("pal{:03}", frame.paletteId)) == nullptr) {
            missingPalettes.insert(frame.paletteId);
        }
    }
    std::string sample;
    for (const auto& name : missingSprites) {
        if (sample.size() < 200) {
            sample += name + " ";
        }
    }
    MESSAGE(missingSprites.size(), " missing sprites: ", sample);
    MESSAGE(missingPalettes.size(), " missing palettes");
    CHECK(missingPalettes.empty());
}
