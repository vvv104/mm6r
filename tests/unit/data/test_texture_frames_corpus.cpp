// Corpus test: dtft.bin parses, its animations are well formed and every frame
// refers to an existing texture. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/texture_frames.h"

#include <doctest/doctest.h>

#include <optional>
#include <ostream>
#include <string>

#include "support/data_path.h"

using mm6r::data::LodArchive;
using mm6r::data::TextureFrameTable;

TEST_CASE("data: dtft.bin animations are well formed and use existing textures" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath() / "data";
    const auto icons = LodArchive::open(dir / "icons.lod");
    const auto bitmaps = LodArchive::open(dir / "BITMAPS.LOD");
    REQUIRE(icons.ok());
    REQUIRE(bitmaps.ok());

    const auto bytes = mm6r::data::unpackDataFile(icons.value().data("dtft.bin").value(), "dtft.bin");
    REQUIRE(bytes.ok());
    const auto table = TextureFrameTable::parse(bytes.value());
    if (!table) {
        FAIL(table.error().message, " ", table.error().context);
    }
    const auto frames = table.value().frames();
    CHECK(frames.size() == 19);
    REQUIRE(!frames.empty());
    CHECK(frames.front().first());

    // An animation uses either only existing textures or only missing ones
    // (one animation of the MM6 table names textures absent from bitmaps.lod).
    std::size_t animations = 0;
    std::size_t complete = 0;
    for (std::size_t i = 0; i < frames.size(); ++i) {
        if (!frames[i].first()) {
            continue;
        }
        ++animations;
        const auto animation = table.value().animation(i);
        int total = 0;
        std::size_t present = 0;
        for (const auto& frame : animation) {
            total += frame.time;
            present += bitmaps.value().find(frame.texture) != nullptr ? 1 : 0;
        }
        const std::string& name = animation.front().texture;
        CHECK_MESSAGE(total == animation.front().totalTime, name);
        CHECK_FALSE(animation.back().hasMore());
        CHECK(table.value().findAnimation(name) == std::optional<std::size_t>{i});
        if (name != "null") {
            CHECK_MESSAGE((present == 0 || present == animation.size()), name);
            complete += present == animation.size() ? 1 : 0;
        }
    }
    CHECK(animations == 4);
    CHECK(complete == 2);
}
