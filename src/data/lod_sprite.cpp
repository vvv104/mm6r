#include "mm6r/data/lod_sprite.h"

#include "mm6r/data/binary_reader.h"
#include "mm6r/data/lod_entry.h"

#include <format>
#include <utility>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kHeaderSize = 32;

struct Line {
    std::int16_t begin = 0;
    std::int16_t end = 0;
    std::uint32_t offset = 0;
};

} // namespace

Result<LodSprite> decodeLodSprite(std::span<const std::byte> entry, std::string_view name) {
    const std::string source(name);
    if (entry.size() < kHeaderSize) {
        return makeError("truncated sprite header", source);
    }
    BinaryReader reader(entry, source);
    LodSprite sprite;
    sprite.name = reader.readFixedString(12).value();
    const std::uint32_t dataSize = reader.read<std::uint32_t>().value();
    sprite.width = reader.read<std::uint16_t>().value();
    sprite.height = reader.read<std::uint16_t>().value();
    sprite.paletteId = reader.read<std::uint16_t>().value();
    sprite.unknown16 = reader.read<std::uint16_t>().value();
    sprite.unknown18 = reader.read<std::uint16_t>().value();
    sprite.unknown1A = reader.read<std::uint16_t>().value();
    const std::uint32_t unpackedSize = reader.read<std::uint32_t>().value();

    std::vector<Line> lines(sprite.height);
    for (Line& line : lines) {
        const auto begin = reader.read<std::int16_t>();
        const auto end = reader.read<std::int16_t>();
        const auto offset = reader.read<std::uint32_t>();
        if (!begin || !end || !offset) {
            return makeError("truncated line table", source);
        }
        line = Line{.begin = begin.value(), .end = end.value(), .offset = offset.value()};
    }
    const auto data = reader.readBytes(dataSize);
    if (!data) {
        return data.error();
    }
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

    const std::size_t width = sprite.width;
    sprite.indices.assign(width * sprite.height, 0);
    sprite.opaque.assign(width * sprite.height, 0);
    for (std::size_t y = 0; y < lines.size(); ++y) {
        const Line& line = lines[y];
        if (line.begin < 0) {
            continue; // empty row
        }
        if (line.end < line.begin || std::cmp_greater_equal(line.end, width)) {
            return makeError(
                std::format("row {} span {}..{} outside width {}", y, line.begin, line.end, width), source);
        }
        const std::size_t length = static_cast<std::size_t>(line.end - line.begin) + 1;
        if (line.offset > pixels.size() || length > pixels.size() - line.offset) {
            return makeError(std::format("row {} span data outside the pixels", y), source);
        }
        const std::size_t row = (y * width) + static_cast<std::size_t>(line.begin);
        for (std::size_t i = 0; i < length; ++i) {
            sprite.indices[row + i] = std::to_integer<std::uint8_t>(pixels[line.offset + i]);
            sprite.opaque[row + i] = 1;
        }
    }
    return sprite;
}

core::Image toImage(const LodSprite& sprite, const Palette& palette) {
    core::Image out(sprite.width, sprite.height);
    for (u32 y = 0; y < sprite.height; ++y) {
        for (u32 x = 0; x < sprite.width; ++x) {
            const std::size_t i = (std::size_t{y} * sprite.width) + x;
            core::Rgba8 color = palette[sprite.indices[i]];
            if (sprite.opaque[i] == 0 || sprite.indices[i] == 0) {
                color.a = 0;
            }
            out.at(x, y) = color;
        }
    }
    return out;
}

} // namespace mm6r::data
