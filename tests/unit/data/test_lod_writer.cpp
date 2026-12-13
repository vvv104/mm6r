#include "mm6r/core/mapped_file.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/lod_writer.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "support/data_path.h"
#include "support/lod_builder.h"

using mm6r::data::LodArchive;
using mm6r::data::LodFile;

namespace {

std::vector<std::byte> bytesOf(std::string_view text) {
    std::vector<std::byte> out;
    std::ranges::transform(text, std::back_inserter(out), [](char c) { return static_cast<std::byte>(c); });
    return out;
}

} // namespace

TEST_CASE("writeLod writes the archive LodArchive reads, the names repeated kept in order") {
    const std::vector<LodFile> files{{.name = "header.bin", .bytes = bytesOf("first")},
                                     {.name = "empty.bin", .bytes = {}},
                                     {.name = "header.bin", .bytes = bytesOf("second")}};
    const auto written = mm6r::data::writeLod("MMVI", "a test", "chapter", files);
    REQUIRE(written.ok());
    CHECK(written.value() == mm6r::test::LodBuilder("MMVI", "a test")
                                 .directory("chapter")
                                 .entry("header.bin", "first")
                                 .entry("empty.bin", "")
                                 .entry("header.bin", "second")
                                 .build());
    const auto read = LodArchive::fromBytes(written.value(), "written");
    REQUIRE(read.ok());
    REQUIRE(read.value().entries().size() == files.size());
    for (std::size_t i = 0; i < files.size(); ++i) {
        const auto& entry = read.value().entries()[i];
        CHECK(entry.name == files[i].name);
        CHECK(entry.directory == "chapter");
        CHECK(std::ranges::equal(read.value().data(entry), files[i].bytes));
    }
}

TEST_CASE("writeLod refuses the names an archive cannot hold") {
    const auto named = [](std::string name) {
        const std::vector<LodFile> files{{.name = std::move(name), .bytes = {}}};
        return mm6r::data::writeLod("MMVI", "", "chapter", files).ok();
    };
    CHECK(named("fifteen.letters"));
    CHECK_FALSE(named("sixteen..letters"));
    CHECK_FALSE(named(""));
    CHECK_FALSE(mm6r::data::writeLod("MMVI", std::string(80, 'a'), "chapter", {}).ok());
}

TEST_CASE("packMapEntry packs a map's state as the game does, its size that of the whole entry") {
    const std::vector<std::byte> state(5000, std::byte{7});
    const auto packed = mm6r::data::packMapEntry(state, "a.dlv");
    REQUIRE(packed.ok());
    const auto& entry = packed.value();
    REQUIRE(entry.size() > 8);
    const auto size = std::to_integer<std::size_t>(entry[0]) + (std::to_integer<std::size_t>(entry[1]) << 8U);
    CHECK(size == entry.size());
    const auto unpacked = mm6r::data::unpackMapEntry(entry, "a.dlv");
    REQUIRE(unpacked.ok());
    CHECK(unpacked.value() == state);
}

// The container of every save of the original written anew is the same, byte
// by byte, but for what the original leaves behind the end of a text in a
// fixed field: those bytes mean nothing (they differ from save to save).
TEST_CASE("saves: the container of the original's saves is written as they are" *
          doctest::skip(!mm6r::test::hasSaves())) {
    constexpr std::size_t kTable = 0x120;
    constexpr std::size_t kRecord = 32;
    constexpr std::size_t kName = 16;
    int saves = 0;
    for (const auto& file : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (file.path().extension() != ".mm6") {
            continue;
        }
        CAPTURE(file.path().filename().string());
        const auto bytes = mm6r::core::MappedFile::open(file.path());
        REQUIRE(bytes.ok());
        const auto save = LodArchive::open(file.path());
        REQUIRE(save.ok());
        std::vector<LodFile> files;
        for (const auto& entry : save.value().entries()) {
            const auto data = save.value().data(entry);
            files.push_back({.name = entry.name, .bytes = {data.begin(), data.end()}});
        }
        const auto written =
            mm6r::data::writeLod(save.value().version(), save.value().description(), "chapter", files);
        REQUIRE(written.ok());
        const auto original = bytes.value().bytes();
        const std::span<const std::byte> ours = written.value();
        REQUIRE(ours.size() == original.size());
        // The numbers of the header, the directory's and the entries', then the data.
        CHECK(std::ranges::equal(ours.subspan(0xA4, 12), original.subspan(0xA4, 12)));
        CHECK(std::ranges::equal(ours.subspan(0x110, kRecord - kName),
                                 original.subspan(0x110, kRecord - kName)));
        for (std::size_t i = 0; i < files.size(); ++i) {
            const std::size_t at = kTable + (i * kRecord) + kName;
            CHECK(
                std::ranges::equal(ours.subspan(at, kRecord - kName), original.subspan(at, kRecord - kName)));
        }
        const std::size_t data = kTable + (files.size() * kRecord);
        CHECK(std::ranges::equal(ours.subspan(data), original.subspan(data)));
        ++saves;
    }
    CHECK(saves > 0);
}
