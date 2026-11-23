#include "mm6r/data/pcx.h"

#include <format>
#include <string>
#include <vector>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kHeader = 128;
constexpr std::size_t kPalette = 768;
constexpr std::byte kManufacturer{0x0A};
constexpr std::byte kPaletteMark{0x0C};
constexpr unsigned kRunMark = 0xC0;
constexpr unsigned kRunCount = 0x3F;

unsigned u8At(std::span<const std::byte> bytes, std::size_t at) {
    return std::to_integer<unsigned>(bytes[at]);
}

unsigned u16At(std::span<const std::byte> bytes, std::size_t at) {
    return u8At(bytes, at) | (u8At(bytes, at + 1) << 8U);
}

} // namespace

Result<core::Image> decodePcx(std::span<const std::byte> bytes, std::string_view name) {
    const auto fail = [&](std::string_view what) { return makeError(std::string(what), std::string(name)); };
    if (bytes.size() < kHeader || bytes[0] != kManufacturer || u8At(bytes, 2) != 1 || u8At(bytes, 3) != 8) {
        return fail("not an 8-bit run-length PCX image");
    }
    const auto width = u16At(bytes, 8) - u16At(bytes, 4) + 1;
    const auto height = u16At(bytes, 10) - u16At(bytes, 6) + 1;
    const auto planes = u8At(bytes, 65);
    const auto lineBytes = u16At(bytes, 66);
    if (width == 0 || height == 0 || width > 0x4000 || height > 0x4000 || (planes != 1 && planes != 3) ||
        lineBytes < width) {
        return fail(std::format("unsupported PCX: {}x{}, {} planes", width, height, planes));
    }
    // The lines, unpacked.
    const std::size_t rowBytes = std::size_t{lineBytes} * planes;
    std::vector<unsigned> unpacked;
    unpacked.reserve(rowBytes * height);
    std::size_t at = kHeader;
    while (unpacked.size() < rowBytes * height) {
        if (at >= bytes.size()) {
            return fail("the image is cut short");
        }
        const auto b = u8At(bytes, at++);
        if ((b & kRunMark) == kRunMark) {
            if (at >= bytes.size()) {
                return fail("the image is cut short");
            }
            const auto value = u8At(bytes, at++);
            for (unsigned i = 0; i < (b & kRunCount); ++i) {
                unpacked.push_back(value);
            }
        } else {
            unpacked.push_back(b);
        }
    }
    core::Image image(width, height);
    if (planes == 3) {
        for (u32 y = 0; y < height; ++y) {
            const std::size_t row = std::size_t{y} * rowBytes;
            for (u32 x = 0; x < width; ++x) {
                image.at(x, y) = {.r = static_cast<u8>(unpacked[row + x]),
                                  .g = static_cast<u8>(unpacked[row + lineBytes + x]),
                                  .b = static_cast<u8>(unpacked[row + (2 * std::size_t{lineBytes}) + x]),
                                  .a = 255};
            }
        }
        return image;
    }
    if (bytes.size() < kPalette + 1 || bytes[bytes.size() - kPalette - 1] != kPaletteMark) {
        return fail("the palette is missing");
    }
    const auto palette = bytes.subspan(bytes.size() - kPalette);
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            const auto index = unpacked[(std::size_t{y} * rowBytes) + x] * 3;
            image.at(x, y) = {.r = static_cast<u8>(u8At(palette, index)),
                              .g = static_cast<u8>(u8At(palette, index + 1)),
                              .b = static_cast<u8>(u8At(palette, index + 2)),
                              .a = 255};
        }
    }
    return image;
}

} // namespace mm6r::data
