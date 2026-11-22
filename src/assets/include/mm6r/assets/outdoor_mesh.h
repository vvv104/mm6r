#pragma once

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/data/odm.h"
#include "mm6r/data/tile_table.h"

#include <optional>
#include <span>
#include <string>

namespace mm6r::assets {

// Map position of the terrain grid corner at `row`, `column` (0..127): cells
// are kOdmCellSize units, row 0 is the north edge (+y), column 0 the west
// edge, the map centre is at x = y = 0; z = height x kOdmHeightScale.
[[nodiscard]] Vec3 terrainCorner(const data::OdmMap& map, std::size_t row, std::size_t column);

// Builds the static mesh of an outdoor map: the terrain, one quad per cell
// between its four corners, textured with the cell's tile once across
// (u from west to east, v from north to south), and the faces of the
// building models as for indoor faces. Cells and faces whose texture does not
// exist, and invisible faces (OdmFace::kInvisible; kept in `invisibleTriangles`), are skipped. Water cells go
// in the under layer; a shore cell (TileDesc::kOverWater) gets the water of its tile set under it there and
// its own texture, colour-keyed, above. Terrain batches are marked
// MeshBatch::terrain. Everything is in sector 0 with
// darkness 0.
WorldMesh buildOutdoorMesh(const data::OdmMap& map, const data::TileTable& tiles,
                           const TextureSizeLookup& textureSize,
                           const data::TextureFrameTable* animations = nullptr);

// The texture of the first water tile of the tile sets of `map`, which its
// sea is drawn with; empty if none.
[[nodiscard]] std::string waterTexture(const data::OdmMap& map, const data::TileTable& tiles);

// Where a map puts the party when it is entered without a place of its own.
struct MapStart {
    Vec3 position{0.0f}; // the feet
    float yaw = 0.0f;    // radians, 0 along +x, counter-clockwise
};

// The decoration named "Party Start" (any letter case) among the decorations
// of an indoor or outdoor map; nullopt if there is none.
[[nodiscard]] std::optional<MapStart> partyStart(std::span<const data::BlvDecoration> decorations);

} // namespace mm6r::assets
