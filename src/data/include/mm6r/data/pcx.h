#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace mm6r::data {

// Decodes a PCX image (ZSoft, run-length encoded), as icons.lod keeps the
// screens of the interface (Makeme.pcx): 8 bits a pixel with the 256-colour
// palette after the image, or 3 planes of 8 bits (24-bit colour). Layout:
//
//   +0   u8 0x0A, u8 version, u8 encoding (1), u8 bits per pixel (8)
//   +4   u16 xmin, ymin, xmax, ymax (inclusive)
//   +65  u8 planes (1 or 3)   +66 u16 bytes per line of a plane
//   +128 the lines; each its planes one after another, a byte 0xC0 | n
//        repeating the next byte n times, any other byte itself
//   (8-bit) the end: 0x0C, then 768 bytes of RGB palette
//
// The pixels come out opaque. `name` names it in errors.
[[nodiscard]] core::Result<core::Image> decodePcx(std::span<const std::byte> bytes, std::string_view name);

// `image` as a PCX of 3 planes, byte for byte as the original writes the
// pictures of its saves (checked on them); its alpha is dropped. Neither
// side may be 0 or over 0x4000.
[[nodiscard]] core::Result<std::vector<std::byte>> encodePcx(const core::Image& image, std::string_view name);

} // namespace mm6r::data
