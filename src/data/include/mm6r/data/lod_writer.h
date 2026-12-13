#pragma once

#include "mm6r/core/result.h"

#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// A file to be put into a LOD archive, its bytes as they are stored there.
struct LodFile {
    std::string name; // at most 15 characters
    std::vector<std::byte> bytes;
};

// The bytes of a LOD archive of one directory, as the saves of the original
// are (LodArchive has the layout; seen on 27 of them): the directory right
// after its record, its entries' table, then their bytes one after another
// in the same order. Names may repeat (a save has two header.bin, the first
// counts). Fails on a name too long or empty.
[[nodiscard]] core::Result<std::vector<std::byte>> writeLod(std::string_view version,
                                                            std::string_view description,
                                                            std::string_view directory,
                                                            std::span<const LodFile> files);

// The entry of a map's state (`unpacked` a *.dlv or *.ddm) as the game stores
// it in a save: u32 the size of the whole entry, u32 unpacked size, zlib
// stream (unpackMapEntry reads it).
[[nodiscard]] core::Result<std::vector<std::byte>> packMapEntry(std::span<const std::byte> unpacked,
                                                                std::string_view name);

} // namespace mm6r::data
