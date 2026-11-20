#include "mm6r/data/lod_archive.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "support/lod_builder.h"
#include "support/temp_dir.h"

using mm6r::data::LodArchive;
using mm6r::test::LodBuilder;
using mm6r::test::TempDir;

namespace {

std::string asString(std::span<const std::byte> bytes) {
    std::string text;
    for (const std::byte b : bytes) {
        text.push_back(static_cast<char>(b));
    }
    return text;
}

std::vector<std::byte> sampleArchive() {
    return LodBuilder("MMVI", "Icons for tests")
        .directory("icons")
        .entry("Class.txt", "table")
        .entry("dsft.bin", "frames")
        .build();
}

} // namespace

TEST_CASE("LodArchive reads the header and the entries") {
    const auto archive = LodArchive::fromBytes(sampleArchive(), "test.lod");
    REQUIRE(archive.ok());
    CHECK(archive.value().version() == "MMVI");
    CHECK(archive.value().description() == "Icons for tests");

    const auto entries = archive.value().entries();
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].name == "Class.txt");
    CHECK(entries[0].directory == "icons");
    CHECK(entries[0].size == 5);
    CHECK(entries[1].name == "dsft.bin");
    CHECK(asString(archive.value().data(entries[1])) == "frames");
}

TEST_CASE("LodArchive finds entries ignoring case") {
    const auto archive = LodArchive::fromBytes(sampleArchive(), "test.lod");
    REQUIRE(archive.ok());
    REQUIRE(archive.value().find("CLASS.TXT") != nullptr);
    CHECK(archive.value().find("class.txt")->name == "Class.txt");
    CHECK(archive.value().find("missing.txt") == nullptr);

    const auto data = archive.value().data("DSFT.BIN");
    REQUIRE(data.ok());
    CHECK(asString(data.value()) == "frames");

    const auto missing = archive.value().data("missing.txt");
    REQUIRE_FALSE(missing.ok());
    CHECK(missing.error().context.find("test.lod") != std::string::npos);
}

TEST_CASE("LodArchive reads every directory") {
    const auto bytes = LodBuilder("GameMMVI", "Maps")
                           .directory("maps")
                           .entry("d01.blv", "dungeon")
                           .directory("chapter")
                           .entry("intro.str", "text")
                           .build();
    const auto archive = LodArchive::fromBytes(bytes, "games.lod");
    REQUIRE(archive.ok());
    REQUIRE(archive.value().entries().size() == 2);
    CHECK(archive.value().find("intro.str")->directory == "chapter");
    CHECK(asString(archive.value().data("d01.blv").value()) == "dungeon");
}

TEST_CASE("LodArchive accepts an empty directory") {
    const auto archive = LodArchive::fromBytes(LodBuilder("MMVI", "").directory("empty").build(), "e.lod");
    REQUIRE(archive.ok());
    CHECK(archive.value().entries().empty());
}

TEST_CASE("LodArchive rejects a wrong signature") {
    auto bytes = sampleArchive();
    bytes[0] = std::byte{'X'};
    const auto archive = LodArchive::fromBytes(bytes, "bad.lod");
    REQUIRE_FALSE(archive.ok());
    CHECK(archive.error().context.find("bad.lod") != std::string::npos);
}

TEST_CASE("LodArchive rejects a truncated header") {
    auto bytes = sampleArchive();
    bytes.resize(0x80);
    CHECK_FALSE(LodArchive::fromBytes(bytes, "short.lod").ok());
}

TEST_CASE("LodArchive rejects a directory outside the file") {
    auto bytes = sampleArchive();
    LodBuilder::write32(bytes, 0x110, static_cast<std::uint32_t>(bytes.size() + 1)); // directory offset
    CHECK_FALSE(LodArchive::fromBytes(bytes, "bad.lod").ok());
}

TEST_CASE("LodArchive rejects an entry outside its directory") {
    auto bytes = sampleArchive();
    // The first entry record follows the single directory header at 0x120.
    LodBuilder::write32(bytes, 0x120 + 20, 0x10000); // entry size
    CHECK_FALSE(LodArchive::fromBytes(bytes, "bad.lod").ok());
}

TEST_CASE("LodArchive opens a file from disk") {
    TempDir dir;
    dir.write("icons.lod", sampleArchive());
    const auto archive = LodArchive::open(dir.path() / "icons.lod");
    REQUIRE(archive.ok());
    CHECK(asString(archive.value().data("Class.txt").value()) == "table");

    CHECK_FALSE(LodArchive::open(dir.path() / "missing.lod").ok());
}
