#pragma once

#include "mm6r/core/result.h"

#include <cstddef>
#include <span>
#include <string_view>
#include <vector>

namespace mm6r::data {

// Decompresses a zlib stream that must expand to exactly `unpackedSize`
// bytes. `name` identifies the data in errors.
core::Result<std::vector<std::byte>> inflate(std::span<const std::byte> compressed, std::size_t unpackedSize,
                                             std::string_view name);

// Entry of games.lod (maps): u32 packed size, u32 unpacked size, zlib
// stream of the packed size. In a save, a map the game wrote itself has the
// size of the whole entry, these 8 bytes with it, in place of the packed size
// (seen on saves of the original); either is read.
core::Result<std::vector<std::byte>> unpackMapEntry(std::span<const std::byte> entry, std::string_view name);

// File entry of icons.lod or bitmaps.lod (text tables, *.bin): a 48-byte
// header, then the data.
//
//   +0   char[16] name
//   +16  u32 pixel size (0 for files; images are not handled here)
//   +20  u32 data size (bytes after the header)
//   +24  20 bytes of image fields, zero for files
//   +40  u32 unpacked size (0: data is stored uncompressed)
//   +44  u32 flags
//
// Source: observed on the MM6 archives (03-data-formats.md).
core::Result<std::vector<std::byte>> unpackDataFile(std::span<const std::byte> entry, std::string_view name);

} // namespace mm6r::data
