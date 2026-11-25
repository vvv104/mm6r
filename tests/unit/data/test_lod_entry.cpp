#include "mm6r/data/lod_entry.h"

#include <doctest/doctest.h>
#include <zlib.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

using mm6r::data::inflate;
using mm6r::data::unpackDataFile;
using mm6r::data::unpackMapEntry;

namespace {

std::vector<std::byte> bytesOf(std::string_view text) {
    std::vector<std::byte> out;
    for (const char c : text) {
        out.push_back(static_cast<std::byte>(c));
    }
    return out;
}

std::string asString(const std::vector<std::byte>& bytes) {
    std::string text;
    for (const std::byte b : bytes) {
        text.push_back(static_cast<char>(b));
    }
    return text;
}

std::vector<std::byte> deflate(std::string_view text) {
    uLongf size = compressBound(static_cast<uLong>(text.size()));
    std::vector<std::byte> out(size);
    const int status = compress(reinterpret_cast<Bytef*>(out.data()), &size,
                                reinterpret_cast<const Bytef*>(text.data()), static_cast<uLong>(text.size()));
    REQUIRE(status == Z_OK);
    out.resize(size);
    return out;
}

void put32(std::vector<std::byte>& out, std::size_t at, std::uint32_t value) {
    for (std::size_t i = 0; i < 4; ++i) {
        out[at + i] = static_cast<std::byte>((value >> (8 * i)) & 0xFFu);
    }
}

std::vector<std::byte> mapEntry(std::string_view text) {
    const auto packed = deflate(text);
    std::vector<std::byte> entry(8);
    put32(entry, 0, static_cast<std::uint32_t>(packed.size()));
    put32(entry, 4, static_cast<std::uint32_t>(text.size()));
    entry.insert(entry.end(), packed.begin(), packed.end());
    return entry;
}

// 48-byte file header followed by `data`.
std::vector<std::byte> dataFile(const std::vector<std::byte>& data, std::uint32_t unpackedSize,
                                std::uint32_t pixelSize = 0) {
    std::vector<std::byte> entry(48);
    const std::string_view name = "class.txt";
    for (std::size_t i = 0; i < name.size(); ++i) {
        entry[i] = static_cast<std::byte>(name[i]);
    }
    put32(entry, 16, pixelSize);
    put32(entry, 20, static_cast<std::uint32_t>(data.size()));
    put32(entry, 40, unpackedSize);
    entry.insert(entry.end(), data.begin(), data.end());
    return entry;
}

const std::string_view kText = "Class\tDescription\r\nKnight\tFights well\r\nCleric\tHeals\r\n";

} // namespace

TEST_CASE("inflate restores a zlib stream of the expected size") {
    const auto result = inflate(deflate(kText), kText.size(), "class.txt");
    REQUIRE(result.ok());
    CHECK(asString(result.value()) == std::string(kText));
}

TEST_CASE("inflate rejects a wrong size and corrupt data") {
    CHECK_FALSE(inflate(deflate(kText), kText.size() + 1, "a").ok());
    CHECK_FALSE(inflate(deflate(kText), kText.size() - 1, "b").ok());

    auto corrupt = deflate(kText);
    corrupt[corrupt.size() / 2] ^= std::byte{0xFF};
    const auto result = inflate(corrupt, kText.size(), "broken.txt");
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().context.find("broken.txt") != std::string::npos);
}

TEST_CASE("unpackMapEntry reads the size header and the stream") {
    const auto result = unpackMapEntry(mapEntry(kText), "d01.blv");
    REQUIRE(result.ok());
    CHECK(asString(result.value()) == std::string(kText));
}

TEST_CASE("unpackMapEntry reads a save's own map, the size of its whole entry first") {
    auto entry = mapEntry(kText);
    put32(entry, 0, static_cast<std::uint32_t>(entry.size()));
    const auto result = unpackMapEntry(entry, "oute3.ddm");
    REQUIRE(result.ok());
    CHECK(asString(result.value()) == std::string(kText));
}

TEST_CASE("unpackMapEntry rejects truncated entries") {
    auto entry = mapEntry(kText);
    CHECK_FALSE(unpackMapEntry(std::vector<std::byte>(entry.begin(), entry.begin() + 6), "short").ok());
    entry.pop_back();
    CHECK_FALSE(unpackMapEntry(entry, "cut").ok());
}

TEST_CASE("unpackDataFile inflates a packed file") {
    const auto result =
        unpackDataFile(dataFile(deflate(kText), static_cast<std::uint32_t>(kText.size())), "x");
    REQUIRE(result.ok());
    CHECK(asString(result.value()) == std::string(kText));
}

TEST_CASE("unpackDataFile copies a stored file") {
    const auto result = unpackDataFile(dataFile(bytesOf(kText), 0), "x");
    REQUIRE(result.ok());
    CHECK(asString(result.value()) == std::string(kText));
}

TEST_CASE("unpackDataFile rejects images and bad sizes") {
    CHECK_FALSE(unpackDataFile(dataFile(bytesOf(kText), 0, 64), "image").ok());

    auto entry = dataFile(bytesOf(kText), 0);
    put32(entry, 20, static_cast<std::uint32_t>(kText.size() + 1)); // data size past the end
    CHECK_FALSE(unpackDataFile(entry, "cut").ok());

    CHECK_FALSE(unpackDataFile(std::vector<std::byte>(40), "short").ok());
}
