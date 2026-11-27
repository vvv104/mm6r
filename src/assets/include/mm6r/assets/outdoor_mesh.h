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

// An outdoor map placed in a world of joined maps (05-rendering.md): moved by
// `offset`, and only its part between `keepMin` and `keepMax` (its own
// coordinates) kept — the cells within, the models whose middle is within —
// so that its band beyond the square the party walks does not cover the
// neighbour drawn there. A neighbour shows its terrain only (the user's
// choice: its buildings and people would slow the drawing down).
struct PlacedMap {
    const data::OdmMap* map = nullptr;
    Vec2 offset{0.0f};
    Vec2 keepMin{-1.0e9f};
    Vec2 keepMax{1.0e9f};
    bool models = true; // its buildings too
    // A neighbour beside the map at the middle (`fitTo`, placed without an
    // offset): its terrain bent to meet that map's along their shared edge
    // (`edge` from each middle), fully there and less and less for
    // kSeamCells cells into it, the heights of the two not being the same
    // there (open-questions.md); null: as it is.
    const data::OdmMap* fitTo = nullptr;
    float edge = 0.0f;
};

// How many cells into a neighbour its terrain is bent to meet the map beside it.
inline constexpr std::size_t kSeamCells = 8;

// The static mesh of several outdoor maps together, each as buildOutdoorMesh
// makes it, placed and cut as it says; one batch per texture for all.
WorldMesh buildOutdoorMesh(std::span<const PlacedMap> maps, const data::TileTable& tiles,
                           const TextureSizeLookup& textureSize,
                           const data::TextureFrameTable* animations = nullptr);

// A neighbour of the map the party is on: `step` maps away (x east, y
// north; -1..1 each).
struct Neighbour {
    IVec2 step{0};
    const data::OdmMap* map = nullptr;
};

// How far beyond the crossing line a neighbour is drawn (the user's choice:
// a band of 16 cells, a corner of them across a diagonal), fading into the
// fog (assets::fogShare).
inline constexpr float kJoinDepth = 8192.0f;

// The map the party is on (with its buildings) and its neighbours (terrain
// only) placed side by side, each `wrap` from the next (the way a position
// moves into the next map, rules::Travel). The map is cut at `edge` (the line
// the party crosses) where a neighbour lies; of a neighbour only a band
// `depth` deep beyond that line is kept (a corner across a diagonal).
[[nodiscard]] std::vector<PlacedMap> joinedMaps(const data::OdmMap& current,
                                                std::span<const Neighbour> neighbours, float edge, float wrap,
                                                float depth = kJoinDepth);

// Whether `point` (a map's own x, y) lies within what `placed` keeps.
[[nodiscard]] bool keeps(const PlacedMap& placed, Vec2 point);

// The texture of the first water tile of the tile sets of `map`, which its
// sea is drawn with; empty if none.
[[nodiscard]] std::string waterTexture(const data::OdmMap& map, const data::TileTable& tiles);

} // namespace mm6r::assets
