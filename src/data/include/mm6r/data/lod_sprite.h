#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/data/lod_image.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// Sprite entry of sprites.lod: an 8-bit image stored as opaque spans per
// row, coloured by a palette from bitmaps.lod.
//
//   +0   char[12] name
//   +12  u32 data size (bytes after the line table)
//   +16  u16 width        +18  u16 height
//   +20  u16 palette id (pal<id> in bitmaps.lod)
//   +22  u16 unknown16    (0 in every MM6 sprite)
//   +24  u16 unknown18
//   +26  u16 unknown1A    (1 or 0xFFFF)
//   +28  u32 unpacked size (0: data stored uncompressed)
//   +32  line table, one 8-byte record per row:
//          i16 begin, i16 end (inclusive; begin -1: empty row), u32 offset
//   then the data, zlib-packed when the unpacked size is set: the pixels of
//   row y's span are at offset, end - begin + 1 bytes.
//
// Source: observed on all 4314 sprites of the MM6 sprites.lod.
struct LodSprite {
    std::string name;
    std::uint16_t width = 0;
    std::uint16_t height = 0;
    std::uint16_t paletteId = 0;
    std::uint16_t unknown16 = 0;
    std::uint16_t unknown18 = 0;
    std::uint16_t unknown1A = 0;
    std::vector<std::uint8_t> indices; // width * height, rows top to bottom
    std::vector<std::uint8_t> opaque;  // 1 inside a row span, 0 outside
};

core::Result<LodSprite> decodeLodSprite(std::span<const std::byte> entry, std::string_view name);

// The sprite as RGBA: pixels outside the row spans and pixels with index 0
// (the cyan colour key that fills the spans around the figure) are transparent.
[[nodiscard]] core::Image toImage(const LodSprite& sprite, const Palette& palette);

} // namespace mm6r::data
