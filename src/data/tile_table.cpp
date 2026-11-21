#include "mm6r/data/tile_table.h"

#include <format>

#include "record_reader.h"

namespace mm6r::data {

namespace {

constexpr std::size_t kTileSize = 26;
constexpr std::size_t kNameSize = 16;

} // namespace

core::Result<TileTable> TileTable::parse(std::span<const std::byte> bytes) {
    const std::string source = "dtile.bin";
    RecordReader in(bytes, source);
    TileTable table;
    table.m_entries.resize(in.count(kTileSize, "tile"));
    for (auto& tile : table.m_entries) {
        tile.texture = in.text(kNameSize);
        in.skip(4); // run-time tile id and bitmap
        tile.tileSet = in.get<std::uint16_t>();
        tile.section = in.get<std::uint16_t>();
        tile.attributes = in.get<std::uint16_t>();
    }
    if (in.failed()) {
        return in.error();
    }
    if (!in.atEnd()) {
        return core::makeError(std::format("{} trailing bytes", bytes.size() - in.position()), source);
    }
    return table;
}

} // namespace mm6r::data
