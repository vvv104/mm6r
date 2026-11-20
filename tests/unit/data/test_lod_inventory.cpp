#include "mm6r/data/lod_inventory.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>
#include <vector>

#include "support/lod_builder.h"

using mm6r::data::describeEntries;
using mm6r::data::LodArchive;
using mm6r::data::LodEntryInfo;
using mm6r::data::LodEntryKind;
using mm6r::test::LodBuilder;

namespace {

std::vector<LodEntryInfo> describe(const std::vector<std::byte>& bytes, const std::string& name) {
    const auto archive = LodArchive::fromBytes(bytes, name);
    REQUIRE(archive.ok());
    return describeEntries(archive.value(), name);
}

} // namespace

TEST_CASE("describeEntries classifies maps and map states") {
    const auto bytes = LodBuilder("GameMMVI", "")
                           .directory("maps")
                           .entry("d01.blv", LodBuilder::mapEntry(10, 500))
                           .entry("OutA1.Odm", LodBuilder::mapEntry(10, 900))
                           .entry("d01.dlv", LodBuilder::mapEntry(4, 40))
                           .entry("oute3.ddm", LodBuilder::mapEntry(4, 60))
                           .build();
    const auto info = describe(bytes, "games.lod");
    REQUIRE(info.size() == 4);
    CHECK(info[0].kind == LodEntryKind::Map);
    CHECK(info[0].unpackedSize == 500);
    CHECK(info[0].storedSize == 18);
    CHECK(info[0].archive == "games.lod");
    CHECK(info[1].kind == LodEntryKind::Map);
    CHECK(info[2].kind == LodEntryKind::MapState);
    CHECK(info[3].kind == LodEntryKind::MapState);
    CHECK(info[0].key.empty());
}

TEST_CASE("describeEntries classifies the chapter directory of new.lod") {
    // new.lod is the running game's state: map states plus raw state files.
    const auto bytes = LodBuilder("MMVI", "newmaps for MMVI")
                           .directory("chapter")
                           .entry("d01.dlv", LodBuilder::mapEntry(6, 300))
                           .entry("party.bin", "raw party")
                           .entry("image.pcx", "picture")
                           .build();
    const auto info = describe(bytes, "new.lod");
    REQUIRE(info.size() == 3);
    CHECK(info[0].kind == LodEntryKind::MapState);
    CHECK(info[0].unpackedSize == 300);
    CHECK(info[1].kind == LodEntryKind::File);
    CHECK(info[1].unpackedSize == 9);
    CHECK(info[2].kind == LodEntryKind::File);
}

TEST_CASE("describeEntries classifies icons entries") {
    const auto bytes = LodBuilder("MMVI", "")
                           .directory("icons")
                           .entry("Footer", LodBuilder::imageEntry("Footer", 64, 32, 100))
                           .entry("pal165", LodBuilder::paletteEntry("pal165"))
                           .entry("Class.txt", LodBuilder::fileEntry("Class.txt", 20, 90))
                           .entry("dsft.bin", LodBuilder::fileEntry("dsft.bin", 12, 0))
                           .entry("d01.evt", LodBuilder::fileEntry("d01.evt", 5, 0))
                           .entry("d01.str", LodBuilder::fileEntry("d01.str", 5, 0))
                           .entry("readme", LodBuilder::fileEntry("readme", 5, 0))
                           .build();
    const auto info = describe(bytes, "icons.lod");
    REQUIRE(info.size() == 7);

    CHECK(info[0].kind == LodEntryKind::Image);
    CHECK(info[0].width == 64);
    CHECK(info[0].height == 32);
    CHECK(info[0].unpackedSize == 64 * 32);
    CHECK(info[0].key == "ui/footer");

    CHECK(info[1].kind == LodEntryKind::Palette);
    CHECK(info[1].key.empty());

    CHECK(info[2].kind == LodEntryKind::TextTable);
    CHECK(info[2].unpackedSize == 90);
    CHECK(info[3].kind == LodEntryKind::BinaryTable);
    CHECK(info[3].unpackedSize == 12); // stored uncompressed
    CHECK(info[4].kind == LodEntryKind::Script);
    CHECK(info[5].kind == LodEntryKind::Strings);
    CHECK(info[6].kind == LodEntryKind::File);
}

TEST_CASE("describeEntries gives bitmaps images texture keys and sprites sprite keys") {
    const auto textures = describe(LodBuilder("MMVI", "")
                                       .directory("bitmaps")
                                       .entry("WtrTyl", LodBuilder::imageEntry("WtrTyl", 8, 8, 10))
                                       .build(),
                                   "bitmaps.lod");
    REQUIRE(textures.size() == 1);
    CHECK(textures[0].key == "tex/wtrtyl");

    const auto sprites = describe(
        LodBuilder("MMVI", "").directory("sprites08").entry("32HAXE", "frame").build(), "sprites.lod");
    REQUIRE(sprites.size() == 1);
    CHECK(sprites[0].kind == LodEntryKind::Sprite);
    CHECK(sprites[0].key == "sprite/32haxe");
    CHECK(sprites[0].unpackedSize == 0);
}

TEST_CASE("describeEntries marks entries it cannot read as unknown") {
    const auto info = describe(LodBuilder("MMVI", "")
                                   .directory("icons")
                                   .entry("tiny", "abc") // shorter than the 48-byte header
                                   .directory("other")
                                   .entry("x.dat", "data")
                                   .build(),
                               "odd.lod");
    REQUIRE(info.size() == 2);
    CHECK(info[0].kind == LodEntryKind::Unknown);
    CHECK(info[1].kind == LodEntryKind::Unknown);
}

TEST_CASE("LodEntryKind has readable names") {
    CHECK(std::string(mm6r::data::kindName(LodEntryKind::Map)) == "map");
    CHECK(std::string(mm6r::data::kindName(LodEntryKind::TextTable)) == "text-table");
}
