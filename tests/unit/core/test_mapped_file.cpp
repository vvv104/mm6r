#include "mm6r/core/mapped_file.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <fstream>
#include <string>
#include <utility>

#include "support/temp_dir.h"

using mm6r::core::MappedFile;
using mm6r::test::TempDir;

namespace {

std::string asString(std::span<const std::byte> bytes) {
    std::string text;
    for (const std::byte b : bytes) {
        text.push_back(static_cast<char>(b));
    }
    return text;
}

} // namespace

TEST_CASE("MappedFile exposes the file contents") {
    TempDir dir;
    dir.write("file.bin", std::string("LOD\0data", 8));

    const auto file = MappedFile::open(dir.path() / "file.bin");
    REQUIRE(file.ok());
    CHECK(file.value().bytes().size() == 8);
    CHECK(asString(file.value().bytes()) == std::string("LOD\0data", 8));
}

TEST_CASE("MappedFile maps an empty file to an empty span") {
    TempDir dir;
    dir.write("empty.bin", "");
    const auto file = MappedFile::open(dir.path() / "empty.bin");
    REQUIRE(file.ok());
    CHECK(file.value().bytes().empty());
}

TEST_CASE("MappedFile reports a missing file with its path") {
    TempDir dir;
    const auto file = MappedFile::open(dir.path() / "missing.lod");
    REQUIRE_FALSE(file.ok());
    CHECK(file.error().context.find("missing.lod") != std::string::npos);
}

TEST_CASE("MappedFile opens a file another handle keeps open for writing") {
    // The original game keeps its archives open while it runs.
    TempDir dir;
    dir.write("busy.lod", "data");
    std::ofstream writer(dir.path() / "busy.lod", std::ios::binary | std::ios::app);
    REQUIRE(writer.is_open());

    const auto file = MappedFile::open(dir.path() / "busy.lod");
    REQUIRE(file.ok());
    CHECK(asString(file.value().bytes()) == "data");
}

TEST_CASE("MappedFile keeps its mapping when moved") {
    TempDir dir;
    dir.write("file.bin", "abc");
    auto opened = MappedFile::open(dir.path() / "file.bin");
    REQUIRE(opened.ok());
    const std::byte* data = opened.value().bytes().data();

    MappedFile moved = std::move(opened).value();
    CHECK(moved.bytes().data() == data);
    CHECK(asString(moved.bytes()) == "abc");

    auto other = MappedFile::open(dir.path() / "file.bin");
    REQUIRE(other.ok());
    moved = std::move(other).value();
    CHECK(asString(moved.bytes()) == "abc");
}
