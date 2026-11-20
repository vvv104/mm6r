#include "mm6r/core/png.h"

#include <doctest/doctest.h>
#include <zlib.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

using mm6r::core::encodePng;
using mm6r::core::Image;
using mm6r::core::Rgba8;

namespace {

std::uint32_t readBe32(const std::vector<std::byte>& bytes, std::size_t at) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value = (value << 8u) | std::to_integer<std::uint32_t>(bytes[at + i]);
    }
    return value;
}

std::string chunkType(const std::vector<std::byte>& bytes, std::size_t at) {
    std::string type;
    for (std::size_t i = 0; i < 4; ++i) {
        type.push_back(static_cast<char>(bytes[at + 4 + i]));
    }
    return type;
}

struct Chunk {
    std::string type;
    std::vector<std::byte> data;
    bool crcOk = false;
};

std::vector<Chunk> chunks(const std::vector<std::byte>& png) {
    std::vector<Chunk> result;
    std::size_t at = 8;
    while (at + 12 <= png.size()) {
        const std::uint32_t length = readBe32(png, at);
        Chunk chunk;
        chunk.type = chunkType(png, at);
        chunk.data.assign(png.begin() + static_cast<std::ptrdiff_t>(at + 8),
                          png.begin() + static_cast<std::ptrdiff_t>(at + 8 + length));
        const auto crc = crc32(0, reinterpret_cast<const Bytef*>(png.data() + at + 4), length + 4);
        chunk.crcOk = crc == readBe32(png, at + 8 + length);
        result.push_back(std::move(chunk));
        at += 12 + length;
    }
    return result;
}

} // namespace

TEST_CASE("encodePng writes a valid RGBA PNG") {
    Image image(3, 2);
    image.at(0, 0) = Rgba8{.r = 255, .g = 0, .b = 0, .a = 255};
    image.at(2, 1) = Rgba8{.r = 1, .g = 2, .b = 3, .a = 0};

    const auto png = encodePng(image);
    const std::vector<std::byte> signature = {std::byte{0x89}, std::byte{'P'},  std::byte{'N'},
                                              std::byte{'G'},  std::byte{'\r'}, std::byte{'\n'},
                                              std::byte{0x1A}, std::byte{'\n'}};
    REQUIRE(png.size() > signature.size());
    CHECK(std::equal(signature.begin(), signature.end(), png.begin()));

    const auto parsed = chunks(png);
    REQUIRE(parsed.size() == 3);
    CHECK(parsed[0].type == "IHDR");
    CHECK(parsed[1].type == "IDAT");
    CHECK(parsed[2].type == "IEND");
    for (const auto& chunk : parsed) {
        CHECK(chunk.crcOk);
    }

    const auto& header = parsed[0].data;
    REQUIRE(header.size() == 13);
    CHECK(readBe32(header, 0) == 3);
    CHECK(readBe32(header, 4) == 2);
    CHECK(std::to_integer<int>(header[8]) == 8); // bit depth
    CHECK(std::to_integer<int>(header[9]) == 6); // RGBA

    // Each row: filter byte 0, then RGBA pixels.
    std::vector<std::byte> raw(std::size_t{2} * (1 + (3 * 4)));
    auto rawSize = static_cast<uLongf>(raw.size());
    REQUIRE(uncompress(reinterpret_cast<Bytef*>(raw.data()), &rawSize,
                       reinterpret_cast<const Bytef*>(parsed[1].data.data()),
                       static_cast<uLong>(parsed[1].data.size())) == Z_OK);
    REQUIRE(rawSize == raw.size());
    CHECK(std::to_integer<int>(raw[0]) == 0);
    CHECK(std::to_integer<int>(raw[1]) == 255); // (0,0) red
    CHECK(std::to_integer<int>(raw[13]) == 0);  // second row filter
    CHECK(std::to_integer<int>(raw[13 + 1 + 8]) == 1);
    CHECK(std::to_integer<int>(raw[13 + 1 + 11]) == 0); // (2,1) alpha
}
