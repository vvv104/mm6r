#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/odm.h"
#include "mm6r/data/tile_table.h"
#include "mm6r/rules/travel.h"

#include <optional>
#include <string>
#include <string_view>

namespace mm6r::game {

// The outdoor maps form a grid named out<column><row>.odm: columns a-e from
// west to east, rows 1-3 from north to south (08-gameplay-systems.md). A
// party walks to a neighbour across an edge, or to a diagonal one across a
// corner.
struct GridStep {
    int east = 0;  // -1 west, +1 east
    int north = 0; // -1 south, +1 north

    bool operator==(const GridStep&) const = default;
};

// Half the side of an outdoor map's terrain square, map units (128 cells of
// 512). The party walks a smaller square (rules::Travel::edge).
inline constexpr float kOutdoorHalfSize = 32768.0f;

// The file name of the outdoor map one `step` away from `file` (an *.odm
// name of the grid, any letter case), lower case; nullopt beyond the border
// of the world or for a name outside the grid.
[[nodiscard]] std::optional<std::string> neighbourMap(std::string_view file, GridStep step);

// The step out of the square the party walks (`edge` from the middle of the
// map) that a position lies past: one axis past an edge, both past a
// corner; nullopt inside (on the edge is inside).
[[nodiscard]] std::optional<GridStep> stepOut(Vec3 position, float edge);

// Whether the terrain cell under `position` has a water tile (shores are
// land); false outside the map or for a map without terrain.
[[nodiscard]] bool overWater(const data::OdmMap& map, const data::TileTable& tiles, Vec3 position);

// The tile set (dtile.bin) of the terrain cell under `position`; nullopt
// outside the map or for a map without terrain.
[[nodiscard]] std::optional<std::uint16_t> tileSetUnder(const data::OdmMap& map, const data::TileTable& tiles,
                                                        Vec3 position);

// The tile set the footsteps on the cell under `position` sound of (read
// from the exe): its tile group's, by the first tile of the group; nullopt
// for the tiles below the groups (90), outside the map or without terrain.
[[nodiscard]] std::optional<std::uint16_t> stepTileSet(const data::OdmMap& map, const data::TileTable& tiles,
                                                       Vec3 position);

// Where a party that left its map at `position` by `step` appears on the
// neighbour: the arrival inset inside the opposite edge (both, across a
// corner), the other coordinate and the height kept.
[[nodiscard]] Vec3 arrivalPosition(Vec3 position, GridStep step, const rules::Travel& travel);

} // namespace mm6r::game
