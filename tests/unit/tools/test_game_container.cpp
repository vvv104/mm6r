#include "mm6r/tools/game_container.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "support/data_path.h"
#include "support/lod_builder.h"
#include "support/temp_dir.h"

using mm6r::test::LodBuilder;
using mm6r::test::TempDir;
using mm6r::tools::GameContainer;
using mm6r::tools::PictureForm;

namespace {

std::string textOf(const std::vector<std::byte>& bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

std::vector<std::byte> bytesOf(std::string_view text) {
    const auto bytes = std::as_bytes(std::span(text));
    return {bytes.begin(), bytes.end()};
}

std::uint32_t u32(const std::vector<std::byte>& bytes, std::size_t at) {
    std::uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) {
        value |= std::to_integer<std::uint32_t>(bytes.at(at + i)) << (8U * i);
    }
    return value;
}

// Every file of the archive is read and is as long as it says.
void checkWhole(const std::filesystem::path& path) {
    CAPTURE(path.string());
    const auto container = GameContainer::open(path, PictureForm::Bmp);
    REQUIRE(container.ok());
    const auto files = container.value().files();
    CHECK_FALSE(files.empty());
    for (std::size_t i = 0; i < files.size(); ++i) {
        CAPTURE(files[i].name);
        const auto bytes = container.value().read(i);
        REQUIRE_MESSAGE(bytes.ok(), bytes.error().message);
        CHECK(bytes.value().size() == files[i].size);
    }
}

} // namespace

TEST_CASE("GameContainer unpacks the files of a save") {
    const auto unpacked = bytesOf("the state of a map");
    const auto packed = mm6r::test::deflate(unpacked);
    std::vector<std::byte> map(8);
    LodBuilder::write32(map, 0, static_cast<std::uint32_t>(packed.size()));
    LodBuilder::write32(map, 4, static_cast<std::uint32_t>(unpacked.size()));
    map.insert(map.end(), packed.begin(), packed.end());
    TempDir dir;
    dir.write("save.mm6", LodBuilder("MMVI", "")
                              .directory("chapter")
                              .entry("d01.dlv", map)
                              .entry("header.bin", "first")
                              .entry("Header.bin", "second")
                              .entry("mm6r.json", "{}")
                              .build());
    const auto save = GameContainer::open(dir.path() / "save.mm6", PictureForm::Bmp);
    REQUIRE(save.ok());
    const auto files = save.value().files();
    REQUIRE(files.size() == 4);
    CHECK(files[0].name == "d01.dlv");
    CHECK(files[0].size == unpacked.size());
    CHECK(files[0].storedSize == map.size());
    CHECK(save.value().read(0).value() == unpacked);
    CHECK(files[1].name == "header.bin");
    CHECK(files[2].name == "Header (2).bin");
    CHECK(textOf(save.value().read(2).value()) == "second");
    CHECK(textOf(save.value().read(3).value()) == "{}");
    CHECK_FALSE(save.value().read(4).ok());
}

TEST_CASE("GameContainer gives pictures as BMP or PNG, palettes as ACT, tables decompressed") {
    // Stored 3x2 image of the indices 1 to 6, its colour 1 red.
    auto image = LodBuilder::headerEntry("Footer", 6, 6, 3, 2, 0, 6 + 768);
    for (std::size_t i = 0; i < 6; ++i) {
        image[48 + i] = static_cast<std::byte>(i + 1);
    }
    image[48 + 6 + 3] = std::byte{200};
    const auto table = mm6r::test::deflate(bytesOf("a table"));
    auto text = LodBuilder::headerEntry("Class.txt", 0, static_cast<std::uint32_t>(table.size()), 0, 0, 7, 0);
    text.insert(text.end(), table.begin(), table.end());
    TempDir dir;
    dir.write("icons.lod", LodBuilder("MMVI", "")
                               .directory("icons")
                               .entry("Footer", image)
                               .entry("Class.txt", text)
                               .entry("pal001", LodBuilder::paletteEntry("pal001"))
                               .entry("a/b:c", image)
                               .build());

    const auto icons = GameContainer::open(dir.path() / "icons.lod", PictureForm::Bmp);
    REQUIRE(icons.ok());
    const auto files = icons.value().files();
    REQUIRE(files.size() == 4);
    CHECK(files[0].name == "Footer.bmp");
    const auto bmp = icons.value().read(0).value();
    REQUIRE(bmp.size() == files[0].size);
    CHECK(textOf(bmp).starts_with("BM"));
    CHECK(u32(bmp, 2) == bmp.size());
    CHECK(u32(bmp, 18) == 3);
    CHECK(u32(bmp, 22) == 2);
    CHECK(u32(bmp, 54 + 4) == 200U << 16U); // blue, green, red
    const auto pixels = u32(bmp, 10);
    CHECK(u32(bmp, pixels) == 0x00060504); // the lowest row first
    CHECK(u32(bmp, pixels + 4) == 0x00030201);
    CHECK(files[1].size == 7);
    CHECK(textOf(icons.value().read(1).value()) == "a table");
    CHECK(files[2].name == "pal001.act");
    CHECK(icons.value().read(2).value().size() == 768);
    CHECK(files[3].name == "a_b_c.bmp");

    const auto png = GameContainer::open(dir.path() / "icons.lod", PictureForm::Png);
    REQUIRE(png.ok());
    CHECK(png.value().files()[0].name == "Footer.png");
    CHECK(textOf(png.value().read(0).value()).starts_with("\x89PNG"));
}

TEST_CASE("GameContainer colours sprites by bitmaps.lod, without it gives them as stored") {
    const auto sprite = LodBuilder::spriteEntry("goblin", 3, {{.begin = 0, .end = 2}}, 4);
    const auto sprites = LodBuilder("MMVI", "").directory("sprites08").entry("goblin", sprite).build();
    TempDir dir;
    dir.write("with/SPRITES.LOD", sprites);
    dir.write("with/BITMAPS.LOD", LodBuilder("MMVI", "")
                                      .directory("bitmaps")
                                      .entry("pal004", LodBuilder::paletteEntry("pal004"))
                                      .build());
    dir.write("without/sprites.lod", sprites);

    const auto with = GameContainer::open(dir.path() / "with" / "SPRITES.LOD", PictureForm::Bmp);
    REQUIRE(with.ok());
    CHECK(with.value().files()[0].name == "goblin.bmp");
    CHECK(with.value().read(0).value().size() == with.value().files()[0].size);

    const auto without = GameContainer::open(dir.path() / "without" / "sprites.lod", PictureForm::Bmp);
    REQUIRE(without.ok());
    CHECK(without.value().files()[0].name == "goblin");
    CHECK(without.value().read(0).value() == sprite);
}

TEST_CASE("GameContainer gives sounds as WAV and videos as SMK") {
    const auto archive = [](std::size_t extra, std::string_view name, std::string_view data) {
        std::vector<std::byte> out(4 + 44 + extra);
        LodBuilder::write32(out, 0, 1);
        for (std::size_t i = 0; i < name.size(); ++i) {
            out[4 + i] = static_cast<std::byte>(name[i]);
        }
        LodBuilder::write32(out, 44, static_cast<std::uint32_t>(out.size()));
        for (std::size_t at = 48; at < out.size(); at += 4) {
            LodBuilder::write32(out, at, static_cast<std::uint32_t>(data.size()));
        }
        const auto bytes = bytesOf(data);
        out.insert(out.end(), bytes.begin(), bytes.end());
        return out;
    };
    TempDir dir;
    dir.write("audio.snd", archive(8, "campfire", "RIFF"));
    dir.write("anims.vid", archive(0, "Stables", "SMK2"));
    dir.write("other.txt", "text");

    const auto snd = GameContainer::open(dir.path() / "audio.snd", PictureForm::Bmp);
    REQUIRE(snd.ok());
    CHECK(snd.value().files()[0].name == "campfire.wav");
    CHECK(textOf(snd.value().read(0).value()) == "RIFF");
    const auto vid = GameContainer::open(dir.path() / "anims.vid", PictureForm::Bmp);
    REQUIRE(vid.ok());
    CHECK(vid.value().files()[0].name == "Stables.smk");
    CHECK(textOf(vid.value().read(0).value()) == "SMK2");
    CHECK_FALSE(GameContainer::open(dir.path() / "other.txt", PictureForm::Bmp).ok());
    CHECK_FALSE(GameContainer::open(dir.path() / "missing.lod", PictureForm::Bmp).ok());
}

TEST_CASE("data: every file of every archive of the game unpacks" * doctest::skip(!mm6r::test::hasData())) {
    const auto game = *mm6r::test::dataPath();
    const std::set<std::string> known{".lod", ".LOD", ".snd", ".SND", ".vid", ".VID"};
    int archives = 0;
    for (const auto& file : std::filesystem::recursive_directory_iterator(game)) {
        if (file.is_regular_file() && known.contains(file.path().extension().string())) {
            checkWhole(file.path());
            ++archives;
        }
    }
    CHECK(archives >= 7);
}

TEST_CASE("saves: every file of the original's saves unpacks" * doctest::skip(!mm6r::test::hasSaves())) {
    for (const auto& file : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        const auto extension = file.path().extension();
        if (extension == ".mm6" || extension == ".MM6") {
            checkWhole(file.path());
        }
    }
}
