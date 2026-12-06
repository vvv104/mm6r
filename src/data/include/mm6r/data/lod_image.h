#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

using Palette = std::array<core::Rgba8, 256>;

// Image entry of icons.lod or bitmaps.lod, as stored: 8-bit palette indices
// per mip level and the palette.
//
// Layout (48-byte header, see lod_entry.h for the common fields):
//   +16  u32 pixel size (width * height of level 0)
//   +20  u32 data size
//   +24  u16 width          +26  u16 height
//   +28  u16 log2 width     +30  u16 log2 height   (0 for non-power-of-two images)
//   +32  u16 unknown20      +34  u16 unknown22     (width - 1, height - 1 for textures)
//   +36  u16 palette id (pal<id> in bitmaps.lod; 0 in icons.lod)
//   +38  u16 unknown26
//   +40  u32 unpacked size (0: data stored uncompressed)
//   +44  u32 flags
//   +48  data: indices of every mip level, level 0 first, each level half
//        the size of the previous one; zlib-packed when unpacked size != 0
//   then 768 bytes of palette, 256 x RGB, 8 bits per channel.
//
// Textures of bitmaps.lod have 4 levels, icons have 1. The embedded palette
// of every texture equals pal<palette id>.
// Source: observed on the MM6 archives (03-data-formats.md).
struct LodImage {
    std::string name;
    std::uint16_t width = 0;
    std::uint16_t height = 0;
    std::uint16_t paletteId = 0;
    std::uint32_t flags = 0;
    std::vector<std::vector<std::uint8_t>> levels; // palette indices, level 0 first
    Palette palette{};
};

core::Result<LodImage> decodeLodImage(std::span<const std::byte> entry, std::string_view name);

// Palette entry (pal*): the 48-byte header, then 768 bytes of RGB.
core::Result<Palette> decodeLodPalette(std::span<const std::byte> entry, std::string_view name);

// Flag of icons.lod images whose palette index 0 is a transparent colour key
// (items, spell icons: cyan or magenta background in the palette).
// Source: observed on the MM6 icons.lod; verified visually (03-data-formats.md).
inline constexpr std::uint32_t kLodImageColorKey = 0x200;

// Which pixels toImage makes transparent: index 0 when the image has
// kLodImageColorKey, or index 0 always (terrain tiles drawn over water,
// whose flag is not set; 03-data-formats.md). Keyed, a pixel of the key's
// colour (pure cyan, 0x07FF in the exe's 16 bits) is transparent too,
// whatever its index: the turn-based mode's hourglass has its cyan at
// another index than 0 (seen in the data).
enum class ColorKey : std::uint8_t { AsFlagged, Index0 };

// Mip level `level` of the image as RGBA. Pixels with index 0 are fully
// transparent as `key` says, every other pixel is opaque; the transparent
// ones take the colour of the picture round them (core::bleedIntoTransparent),
// so that a smoothed edge shows no key colour.
[[nodiscard]] core::Image toImage(const LodImage& image, std::size_t level = 0,
                                  ColorKey key = ColorKey::AsFlagged);

} // namespace mm6r::data
