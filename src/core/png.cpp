#include "mm6r/core/png.h"

#include <zlib.h>

#include <array>
#include <cstdint>
#include <string_view>

namespace mm6r::core {

namespace {

void appendBe32(std::vector<std::byte>& out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        out.push_back(static_cast<std::byte>((value >> static_cast<unsigned>(shift)) & 0xFFu));
    }
}

void appendChunk(std::vector<std::byte>& out, std::string_view type, const std::vector<std::byte>& data) {
    appendBe32(out, static_cast<std::uint32_t>(data.size()));
    const std::size_t typeStart = out.size();
    for (const char c : type) {
        out.push_back(static_cast<std::byte>(c));
    }
    out.insert(out.end(), data.begin(), data.end());
    const uLong crc = crc32(0, reinterpret_cast<const Bytef*>(out.data() + typeStart),
                            static_cast<uInt>(out.size() - typeStart));
    appendBe32(out, static_cast<std::uint32_t>(crc));
}

} // namespace

std::vector<std::byte> encodePng(const Image& image) {
    constexpr std::array<std::uint8_t, 8> kSignature = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<std::byte> out;
    out.reserve(kSignature.size());
    for (const std::uint8_t b : kSignature) {
        out.push_back(static_cast<std::byte>(b));
    }

    std::vector<std::byte> header;
    appendBe32(header, image.width());
    appendBe32(header, image.height());
    // Bit depth 8, colour type RGBA, deflate, filter method 0, no interlace.
    constexpr std::array<std::uint8_t, 5> kFormat = {8, 6, 0, 0, 0};
    for (const std::uint8_t b : kFormat) {
        header.push_back(static_cast<std::byte>(b));
    }
    appendChunk(out, "IHDR", header);

    std::vector<std::byte> raw;
    raw.reserve(static_cast<std::size_t>(image.height()) * ((std::size_t{image.width()} * 4) + 1));
    for (u32 y = 0; y < image.height(); ++y) {
        raw.push_back(std::byte{0}); // filter: none
        for (u32 x = 0; x < image.width(); ++x) {
            const Rgba8& p = image.at(x, y);
            raw.push_back(static_cast<std::byte>(p.r));
            raw.push_back(static_cast<std::byte>(p.g));
            raw.push_back(static_cast<std::byte>(p.b));
            raw.push_back(static_cast<std::byte>(p.a));
        }
    }
    uLongf packedSize = compressBound(static_cast<uLong>(raw.size()));
    std::vector<std::byte> packed(packedSize);
    compress(reinterpret_cast<Bytef*>(packed.data()), &packedSize, reinterpret_cast<const Bytef*>(raw.data()),
             static_cast<uLong>(raw.size()));
    packed.resize(packedSize);
    appendChunk(out, "IDAT", packed);
    appendChunk(out, "IEND", {});
    return out;
}

} // namespace mm6r::core
