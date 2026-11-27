#include "mm6r/assets/outdoor_mesh.h"

#include "mm6r/assets/indoor_sprites.h"

#include <glm/common.hpp>

#include <algorithm>
#include <array>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mesh_builder.h"

namespace mm6r::assets {

namespace {

// The texture of the first water tile of `tileSet`.
std::optional<std::string> waterOf(std::span<const data::TileDesc> tiles, std::uint16_t tileSet) {
    for (const auto& tile : tiles) {
        if (tile.tileSet == tileSet && tile.water() && !tile.texture.empty()) {
            return tile.texture;
        }
    }
    return std::nullopt;
}

} // namespace

Vec3 terrainCorner(const data::OdmMap& map, std::size_t row, std::size_t column) {
    constexpr auto kHalf = static_cast<std::int64_t>(data::kOdmCells / 2);
    const std::size_t index = (row * data::kOdmCells) + column;
    const std::uint8_t height = index < map.heights.size() ? map.heights[index] : 0;
    return {static_cast<float>((static_cast<std::int64_t>(column) - kHalf) * data::kOdmCellSize),
            static_cast<float>((kHalf - static_cast<std::int64_t>(row)) * data::kOdmCellSize),
            static_cast<float>(std::int64_t{height} * data::kOdmHeightScale)};
}

namespace {

// Adds the terrain and the models of `placed` to `builder`.
void addMap(MeshBuilder& builder, std::span<const data::TileDesc> entries, const PlacedMap& placed) {
    const auto& map = *placed.map;
    const Vec3 offset(placed.offset, 0.0f);
    // Along the edge shared with the map it is fitted to: the axis across it
    // and the side of that map it lies on.
    const int axis = std::abs(placed.offset.x) > 0.0f ? 0 : 1;
    const float side = placed.offset[axis] > 0.0f ? 1.0f : -1.0f;
    const auto heightOf = [](const data::OdmMap& of, Vec2 at) {
        constexpr auto kHalf = static_cast<float>(data::kOdmCells) / 2.0f;
        constexpr auto kCell = static_cast<float>(data::kOdmCellSize);
        const auto column =
            static_cast<std::size_t>(std::clamp(std::lround((at.x / kCell) + kHalf), 0L, 127L));
        const auto row = static_cast<std::size_t>(std::clamp(std::lround(kHalf - (at.y / kCell)), 0L, 127L));
        return terrainCorner(of, row, column).z;
    };
    const auto corner = [&](std::size_t row, std::size_t column) {
        Vec3 position = terrainCorner(map, row, column);
        if (placed.fitTo != nullptr) {
            // Its own edge there, and the other map's.
            const float cells =
                ((position[axis] * side) + placed.edge) / static_cast<float>(data::kOdmCellSize);
            const float weight = 1.0f - (cells / static_cast<float>(kSeamCells));
            if (weight > 0.0f) {
                Vec2 own(position);
                own[axis] = -side * placed.edge;
                Vec2 other = own;
                other[axis] = side * placed.edge;
                position.z += (heightOf(*placed.fitTo, other) - heightOf(map, own)) * std::min(weight, 1.0f);
            }
        }
        return position + offset;
    };

    // Terrain: the cell between corners (row, column) and (row + 1, column + 1).
    for (std::size_t row = 0; row + 1 < data::kOdmCells; ++row) {
        for (std::size_t column = 0; column + 1 < data::kOdmCells; ++column) {
            const std::size_t cell = (row * data::kOdmCells) + column;
            if (cell >= map.tiles.size()) {
                continue;
            }
            const Vec3 middle =
                (terrainCorner(map, row, column) + terrainCorner(map, row + 1, column + 1)) / 2.0f;
            if (!keeps(placed, Vec2(middle))) {
                continue;
            }
            const std::size_t tile = data::terrainTileIndex(map, map.tiles[cell]);
            if (tile >= entries.size() || entries[tile].texture.empty() ||
                !builder.textureSize(entries[tile].texture)) {
                continue;
            }
            const auto& desc = entries[tile];
            const std::array<MeshBuilder::Corner, 4> corners{{
                {.position = corner(row, column), .u = 0.0f, .v = 0.0f},
                {.position = corner(row, column + 1), .u = 1.0f, .v = 0.0f},
                {.position = corner(row + 1, column + 1), .u = 1.0f, .v = 1.0f},
                {.position = corner(row + 1, column), .u = 0.0f, .v = 1.0f},
            }};
            if (desc.water()) {
                builder.addPolygon(desc.texture, corners, 0.0f, 0,
                                   {.layer = MeshBatch::kUnderLayer, .water = true, .terrain = true});
            } else if (desc.overWater()) {
                // A shore: the water of its tile set under it, showing where
                // its index 0 is.
                if (const auto water = waterOf(entries, desc.tileSet); water && builder.textureSize(*water)) {
                    builder.addPolygon(*water, corners, 0.0f, 0,
                                       {.layer = MeshBatch::kUnderLayer, .water = true, .terrain = true});
                }
                builder.addPolygon(desc.texture, corners, 0.0f, 0, {.colorKey = true, .terrain = true});
            } else {
                builder.addPolygon(desc.texture, corners, 0.0f, 0, {.terrain = true});
            }
        }
    }

    // Buildings: those whose middle is kept.
    if (!placed.models) {
        return;
    }
    std::vector<MeshBuilder::Corner> corners;
    for (const auto& model : map.models) {
        if (model.vertices.empty()) {
            continue;
        }
        Vec2 low(model.vertices[0][0], model.vertices[0][1]);
        Vec2 high = low;
        for (const auto& v : model.vertices) {
            low = glm::min(low, Vec2(v[0], v[1]));
            high = glm::max(high, Vec2(v[0], v[1]));
        }
        if (!keeps(placed, (low + high) / 2.0f)) {
            continue;
        }
        const auto at = [&](std::size_t id) {
            const auto& v = model.vertices[id];
            return Vec3(static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2])) +
                   offset;
        };
        for (const auto& face : model.faces) {
            if (face.vertices.size() < 3) {
                continue;
            }
            if (face.invisible()) {
                std::vector<Vec3> outline;
                outline.reserve(face.vertices.size());
                for (const auto id : face.vertices) {
                    outline.push_back(at(id));
                }
                builder.addInvisible(outline);
                continue;
            }
            const auto size = builder.textureSize(face.texture);
            if (!size) {
                continue;
            }
            corners.clear();
            for (std::size_t i = 0; i < face.vertices.size(); ++i) {
                corners.push_back({.position = at(face.vertices[i]),
                                   .u = static_cast<float>(face.textureU[i] + face.textureDeltaU) /
                                        static_cast<float>(size->x),
                                   .v = static_cast<float>(face.textureV[i] + face.textureDeltaV) /
                                        static_cast<float>(size->y)});
            }
            builder.addPolygon(face.texture, corners, 0.0f, 0);
        }
    }
}

} // namespace

std::vector<PlacedMap> joinedMaps(const data::OdmMap& current, std::span<const Neighbour> neighbours,
                                  float edge, float wrap, float depth) {
    constexpr float kFar = 1.0e9f;
    std::vector<std::pair<IVec2, PlacedMap>> placed{{IVec2(0), {.map = &current}}};
    for (const auto& neighbour : neighbours) {
        if (neighbour.map != nullptr) {
            placed.push_back(
                {neighbour.step,
                 {.map = neighbour.map,
                  .offset = Vec2(neighbour.step) * wrap,
                  .models = false,
                  // Beside the map, not across a corner: fitted to it.
                  .fitTo = std::abs(neighbour.step.x) + std::abs(neighbour.step.y) == 1 ? &current : nullptr,
                  .edge = edge}});
        }
    }
    const auto lies = [&placed](IVec2 at) {
        return std::ranges::any_of(placed, [at](const auto& entry) { return entry.first == at; });
    };
    // What is drawn of the world: the square the party walks and `depth`
    // beyond it on each side where neighbours lie.
    Vec2 low(-kFar);
    Vec2 high(kFar);
    for (const auto& [at, map] : placed) {
        for (int axis = 0; axis < 2; ++axis) {
            if (at[axis] < 0) {
                low[axis] = -edge - depth;
            } else if (at[axis] > 0) {
                high[axis] = edge + depth;
            }
        }
    }
    std::vector<PlacedMap> maps;
    maps.reserve(placed.size());
    for (auto [at, map] : placed) {
        // Its part of the world, cut at the crossing lines towards the others.
        Vec2 from(-kFar);
        Vec2 to(kFar);
        for (int axis = 0; axis < 2; ++axis) {
            IVec2 step(0);
            step[axis] = 1;
            const float middle = static_cast<float>(at[axis]) * wrap;
            from[axis] = std::max(lies(at - step) ? middle - edge : -kFar, low[axis]);
            to[axis] = std::min(lies(at + step) ? middle + edge : kFar, high[axis]);
        }
        map.keepMin = from - map.offset;
        map.keepMax = to - map.offset;
        maps.push_back(map);
    }
    return maps;
}

bool keeps(const PlacedMap& placed, Vec2 point) {
    return point.x >= placed.keepMin.x && point.y >= placed.keepMin.y && point.x <= placed.keepMax.x &&
           point.y <= placed.keepMax.y;
}

WorldMesh buildOutdoorMesh(std::span<const PlacedMap> maps, const data::TileTable& tiles,
                           const TextureSizeLookup& textureSize, const data::TextureFrameTable* animations) {
    MeshBuilder builder(textureSize);
    for (const auto& placed : maps) {
        if (placed.map != nullptr) {
            addMap(builder, tiles.entries(), placed);
        }
    }
    return builder.finish(animations);
}

WorldMesh buildOutdoorMesh(const data::OdmMap& map, const data::TileTable& tiles,
                           const TextureSizeLookup& textureSize, const data::TextureFrameTable* animations) {
    const std::array<PlacedMap, 1> one{{{.map = &map}}};
    return buildOutdoorMesh(one, tiles, textureSize, animations);
}

std::string waterTexture(const data::OdmMap& map, const data::TileTable& tiles) {
    for (const auto& tile : tiles.entries()) {
        const bool ofMap = std::ranges::any_of(
            map.tileGroups, [&tile](const auto& group) { return group[0] == tile.tileSet; });
        if (ofMap && tile.water() && !tile.texture.empty()) {
            return tile.texture;
        }
    }
    return {};
}

} // namespace mm6r::assets
