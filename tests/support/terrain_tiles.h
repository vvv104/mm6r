#pragma once

#include "mm6r/data/odm.h"
#include "mm6r/data/tile_table.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace mm6r::test {

// dtile.bin of two tiles: 0 grass (land), 1 water.
inline data::TileTable landAndWaterTiles() {
    std::vector<std::byte> bytes(4 + (2 * 26));
    bytes[0] = std::byte{2};
    // Record 1: attributes (u16 at +24) = water.
    bytes[4 + 26 + 24] = std::byte{static_cast<std::uint8_t>(data::TileDesc::kWater)};
    return data::TileTable::parse(bytes).value();
}

// An outdoor map whose every cell has terrain tile value `tile`.
inline data::OdmMap terrainOf(std::uint8_t tile) {
    data::OdmMap map;
    map.heights.assign(data::kOdmCells * data::kOdmCells, 0);
    map.tiles.assign(data::kOdmCells * data::kOdmCells, tile);
    map.attributes.assign(data::kOdmCells * data::kOdmCells, 0);
    return map;
}

} // namespace mm6r::test
