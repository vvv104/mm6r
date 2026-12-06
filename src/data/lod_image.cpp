#include "mm6r/data/lod_image.h"

#include "mm6r/data/binary_reader.h"
#include "mm6r/data/lod_entry.h"

#include <format>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kHeaderSize = 48;
constexpr std::size_t kPaletteBytes = 768;
constexpr int kMaxLevels = 4;

Palette readPalette(std::span<const std::byte> rgb) {
    Palette palette{};
    for (std::size_t i = 0; i < palette.size(); ++i) {
        const std::size_t at = 3 * i;
        palette[i] = core::Rgba8{.r = std::to_integer<u8>(rgb[at]),
                                 .g = std::to_integer<u8>(rgb[at + 1]),
                                 .b = std::to_integer<u8>(rgb[at + 2]),
                                 .a = 255};
    }
    return palette;
}

} // namespace

Result<LodImage> decodeLodImage(std::span<const std::byte> entry, std::string_view name) {
    const std::string source(name);
    if (entry.size() < kHeaderSize) {
        return makeError("truncated image header", source);
    }
    BinaryReader reader(entry, source);
    (void)reader.seek(16);
    const std::uint32_t pixelSize = reader.read<std::uint32_t>().value();
    const std::uint32_t dataSize = reader.read<std::uint32_t>().value();
    LodImage image;
    image.name = source;
    image.width = reader.read<std::uint16_t>().value();
    image.height = reader.read<std::uint16_t>().value();
    (void)reader.seek(36);
    image.paletteId = reader.read<std::uint16_t>().value();
    (void)reader.seek(40);
    const std::uint32_t unpackedSize = reader.read<std::uint32_t>().value();
    image.flags = reader.read<std::uint32_t>().value();

    if (pixelSize == 0) {
        return makeError("entry is a file, not an image", source);
    }
    if (pixelSize != std::uint32_t{image.width} * image.height) {
        return makeError(
            std::format("pixel size {} does not match {}x{}", pixelSize, image.width, image.height), source);
    }
    const auto data = reader.readBytes(dataSize);
    if (!data) {
        return data.error();
    }
    const auto rgb = reader.readBytes(kPaletteBytes);
    if (!rgb) {
        return makeError("missing palette", source);
    }
    image.palette = readPalette(rgb.value());

    std::vector<std::byte> pixels;
    if (unpackedSize != 0) {
        auto unpacked = inflate(data.value(), unpackedSize, name);
        if (!unpacked) {
            return unpacked.error();
        }
        pixels = std::move(unpacked).value();
    } else {
        pixels.assign(data.value().begin(), data.value().end());
    }

    // The data holds level 0 and then levels of half the size each.
    std::size_t total = 0;
    int levels = 0;
    while (levels < kMaxLevels && total < pixels.size()) {
        total += std::size_t{static_cast<std::uint16_t>(image.width >> levels)} *
                 static_cast<std::uint16_t>(image.height >> levels);
        ++levels;
    }
    if (total != pixels.size()) {
        return makeError(std::format("{} bytes of pixels are not a set of mip levels of {}x{}", pixels.size(),
                                     image.width, image.height),
                         source);
    }
    std::size_t offset = 0;
    for (int level = 0; level < levels; ++level) {
        const std::size_t size = std::size_t{static_cast<std::uint16_t>(image.width >> level)} *
                                 static_cast<std::uint16_t>(image.height >> level);
        std::vector<std::uint8_t> indices(size);
        for (std::size_t i = 0; i < size; ++i) {
            indices[i] = std::to_integer<std::uint8_t>(pixels[offset + i]);
        }
        image.levels.push_back(std::move(indices));
        offset += size;
    }
    return image;
}

Result<Palette> decodeLodPalette(std::span<const std::byte> entry, std::string_view name) {
    if (entry.size() < kHeaderSize + kPaletteBytes) {
        return makeError("truncated palette", std::string(name));
    }
    return readPalette(entry.subspan(kHeaderSize, kPaletteBytes));
}

core::Image toImage(const LodImage& image, std::size_t level, ColorKey key) {
    if (level >= image.levels.size()) {
        return {};
    }
    const auto width = static_cast<u32>(image.width >> level);
    const auto height = static_cast<u32>(image.height >> level);
    core::Image out(width, height);
    const auto& indices = image.levels[level];
    const bool colorKey = key == ColorKey::Index0 || (image.flags & kLodImageColorKey) != 0;
    // The key's colour in the exe's 16 bits (5, 6, 5): no red, full green and blue.
    const auto keyColour = [](core::Rgba8 c) {
        return (c.r >> 3) == 0 && (c.g >> 2) == 63 && (c.b >> 3) == 31;
    };
    auto& pixels = out.pixels();
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        const std::uint8_t index = indices[i];
        core::Rgba8 color = image.palette[index];
        if (colorKey && (index == 0 || keyColour(color))) {
            color.a = 0;
        }
        pixels[i] = color;
    }
    if (colorKey) {
        core::bleedIntoTransparent(out);
    }
    return out;
}

} // namespace mm6r::data
