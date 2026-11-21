#pragma once

#include "mm6r/core/result.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace mm6r::data {

// One terrain tile of dtile.bin (icons.lod).
//
// Record, 26 bytes: char[16] texture name (bitmaps.lod; empty for unused
// entries), u16 tile id and u16 bitmap (run time; 0 in the file), u16 tile
// set, u16 section (position in its set), u16 attributes.
//
// Source: observed on the 882 records of the MM6 table (03-data-formats.md).
struct TileDesc {
    std::string texture;
    std::uint16_t tileSet = 0;
    std::uint16_t section = 0;
    std::uint16_t attributes = 0;
};

// dtile.bin: u32 count, records.
class TileTable {
public:
    static core::Result<TileTable> parse(std::span<const std::byte> bytes);

    [[nodiscard]] std::span<const TileDesc> entries() const noexcept { return m_entries; }

private:
    std::vector<TileDesc> m_entries;
};

} // namespace mm6r::data
