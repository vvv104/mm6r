// Corpus test: every LOD archive of the player's installation opens and every
// entry lies inside it. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>

#include "support/data_path.h"

using mm6r::data::LodArchive;

TEST_CASE("data: every LOD archive opens" * doctest::skip(!mm6r::test::hasData())) {
    const std::filesystem::path dataDir = *mm6r::test::dataPath() / "data";
    REQUIRE(std::filesystem::is_directory(dataDir));

    int archives = 0;
    for (const auto& file : std::filesystem::directory_iterator(dataDir)) {
        std::string extension = file.path().extension().string();
        for (char& c : extension) {
            c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
        }
        if (extension != ".lod") {
            continue;
        }
        CAPTURE(file.path().filename().string());
        const auto archive = LodArchive::open(file.path());
        if (!archive) {
            FAIL(archive.error().message, " ", archive.error().context);
        }
        CHECK_FALSE(archive.value().entries().empty());
        for (const auto& entry : archive.value().entries()) {
            CHECK_FALSE(entry.name.empty());
            CHECK(archive.value().data(entry).size() == entry.size);
        }
        ++archives;
    }
    CHECK(archives > 0);
}

namespace {

// Pixel size field of a 48-byte icons/bitmaps entry header; 0 marks a file.
std::uint32_t pixelSize(std::span<const std::byte> entry) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value |= std::to_integer<std::uint32_t>(entry[16 + i]) << (8 * i);
    }
    return value;
}

} // namespace

TEST_CASE("data: every map in games.lod unpacks" * doctest::skip(!mm6r::test::hasData())) {
    const auto archive = LodArchive::open(*mm6r::test::dataPath() / "data" / "games.lod");
    REQUIRE(archive.ok());
    for (const auto& entry : archive.value().entries()) {
        CAPTURE(entry.name);
        const auto unpacked = mm6r::data::unpackMapEntry(archive.value().data(entry), entry.name);
        if (!unpacked) {
            FAIL(unpacked.error().message, " ", unpacked.error().context);
        }
        CHECK_FALSE(unpacked.value().empty());
    }
}

TEST_CASE("data: every file in icons.lod and bitmaps.lod unpacks" * doctest::skip(!mm6r::test::hasData())) {
    int files = 0;
    for (const char* name : {"icons.lod", "BITMAPS.LOD"}) {
        const auto archive = LodArchive::open(*mm6r::test::dataPath() / "data" / name);
        REQUIRE(archive.ok());
        for (const auto& entry : archive.value().entries()) {
            const auto bytes = archive.value().data(entry);
            REQUIRE(bytes.size() >= 48);
            if (pixelSize(bytes) != 0) {
                continue; // images are decoded in M2
            }
            CAPTURE(entry.name);
            const auto unpacked = mm6r::data::unpackDataFile(bytes, entry.name);
            if (!unpacked) {
                FAIL(unpacked.error().message, " ", unpacked.error().context);
            }
            ++files;
        }
    }
    CHECK(files > 0);
    MESSAGE(files, " files unpacked");
}
