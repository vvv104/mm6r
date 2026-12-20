#pragma once

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/data/odm.h"
#include "mm6r/data/tile_table.h"

#include <functional>
#include <optional>
#include <span>
#include <string>

namespace mm6r::assets {

// Map position of the terrain grid corner at `row`, `column` (0..127): cells
// are kOdmCellSize units, row 0 is the north edge (+y), column 0 the west
// edge, the map centre is at x = y = 0; z = height x kOdmHeightScale.
[[nodiscard]] Vec3 terrainCorner(const data::OdmMap& map, std::size_t row, std::size_t column);

// The normal of the terrain at the grid corner `row`, `column`, from the
// slopes between its neighbours (one-sided at the map's edge): the
// terrain's light is smooth across its cells.
[[nodiscard]] Vec3 terrainNormal(const data::OdmMap& map, std::size_t row, std::size_t column);

// Builds the static mesh of an outdoor map: the terrain, one quad per cell
// between its four corners, textured with the cell's tile once across
// (u from west to east, v from north to south), and the faces of the
// building models as for indoor faces. Cells and faces whose texture does not
// exist, and invisible faces (OdmFace::kInvisible; kept in `invisibleTriangles`), are skipped. Water cells go
// in the under layer; a shore cell (TileDesc::kOverWater) gets the water of its tile set under it there and
// its own texture, colour-keyed, above. Terrain batches are marked
// MeshBatch::terrain. Everything is in sector 0 with
// darkness 0; the terrain's vertices have its normal at their corner
// (terrainNormal), the faces' their plane's.
WorldMesh buildOutdoorMesh(const data::OdmMap& map, const data::TileTable& tiles,
                           const TextureSizeLookup& textureSize,
                           const data::TextureFrameTable* animations = nullptr);

// Whether the point (`x`, `y`) of the picture of tile `tile` (its index in
// the tile table), each from 0 to 1, x to the east and y to the south, is
// land: for the shore tiles drawn over the water, their opaque pixels.
using ShoreLand = std::function<bool(std::size_t tile, float x, float y)>;

// How far each point of a grid `side` points square over the terrain
// (row 0 the north edge, the terrain's whole width across, its middle at the
// map's) lies from the land, in map units, up to `most`: the land is every
// cell whose tile is neither water nor a shore over water, and the points of
// the shore cells `shore` tells are land (none without it), and so are the
// points within each of `islets` (x, y its middle, z its radius: the rocks
// standing in the water, water_sprites.h); beyond the map, water (the foam
// and the shallow water by the shore, 05-rendering.md).
[[nodiscard]] std::vector<float> landDistance(const data::OdmMap& map, const data::TileTable& tiles,
                                              std::size_t side, float most, const ShoreLand& shore = {},
                                              std::span<const Vec3> islets = {});

// The same grid's distance from the water, up to `most`: 0 on the water, how
// far into the land elsewhere (the waves washing onto the shore).
[[nodiscard]] std::vector<float> waterDistance(const data::OdmMap& map, const data::TileTable& tiles,
                                               std::size_t side, float most, const ShoreLand& shore = {},
                                               std::span<const Vec3> islets = {});

// How open the water about each point of `distance` (landDistance, `side`
// points square) is: the farthest from the land any point lies within
// `reach` points of it either way. Small in a river or a strait, large by
// the sea, where the waves break (05-rendering.md).
[[nodiscard]] std::vector<float> openWater(std::span<const float> distance, std::size_t side,
                                           std::size_t reach);

// Whither the water of each point of `distance` (landDistance, `side` points
// square, row 0 the north) flows, given how open the water about it is
// (`open`, openWater): a river runs to the open water it falls into (as
// open as `sea` or more), down its way along the water there; the open
// water itself, a lake that falls into none and the land do not flow (0, 0).
// Unit vectors, x east and y north, smoothed along the banks.
[[nodiscard]] std::vector<Vec2> riverFlow(std::span<const float> distance, std::span<const float> open,
                                          std::size_t side, float sea);

// The height of the highest face of `map`'s models bearing a water tile's
// texture (a pool, a well, assets::buildOutdoorMesh) that lies under the
// point `at` and not above `highest`; none if none does.
[[nodiscard]] std::optional<float> modelWaterUnder(const data::OdmMap& map, const data::TileTable& tiles,
                                                   Vec2 at, float highest);

// The texture of the first water tile of the tile sets of `map`, which its
// sea is drawn with; empty if none.
[[nodiscard]] std::string waterTexture(const data::OdmMap& map, const data::TileTable& tiles);

} // namespace mm6r::assets
