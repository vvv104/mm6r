#include "mm6r/assets/outdoor_mesh.h"

#include "mm6r/assets/indoor_sprites.h"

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

WorldMesh buildOutdoorMesh(const data::OdmMap& map, const data::TileTable& tiles,
                           const TextureSizeLookup& textureSize, const data::TextureFrameTable* animations) {
    MeshBuilder builder(textureSize);
    const auto entries = tiles.entries();

    // Terrain: the cell between corners (row, column) and (row + 1, column + 1).
    for (std::size_t row = 0; row + 1 < data::kOdmCells; ++row) {
        for (std::size_t column = 0; column + 1 < data::kOdmCells; ++column) {
            const std::size_t cell = (row * data::kOdmCells) + column;
            if (cell >= map.tiles.size()) {
                continue;
            }
            const std::size_t tile = data::terrainTileIndex(map, map.tiles[cell]);
            if (tile >= entries.size() || entries[tile].texture.empty() ||
                !builder.textureSize(entries[tile].texture)) {
                continue;
            }
            const auto& desc = entries[tile];
            const std::array<MeshBuilder::Corner, 4> corners{{
                {.position = terrainCorner(map, row, column), .u = 0.0f, .v = 0.0f},
                {.position = terrainCorner(map, row, column + 1), .u = 1.0f, .v = 0.0f},
                {.position = terrainCorner(map, row + 1, column + 1), .u = 1.0f, .v = 1.0f},
                {.position = terrainCorner(map, row + 1, column), .u = 0.0f, .v = 1.0f},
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

    // Buildings.
    std::vector<MeshBuilder::Corner> corners;
    for (const auto& model : map.models) {
        for (const auto& face : model.faces) {
            if (face.vertices.size() < 3) {
                continue;
            }
            if (face.invisible()) {
                std::vector<Vec3> outline;
                for (const auto id : face.vertices) {
                    const auto& v = model.vertices[id];
                    outline.emplace_back(static_cast<float>(v[0]), static_cast<float>(v[1]),
                                         static_cast<float>(v[2]));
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
                const auto& v = model.vertices[face.vertices[i]];
                corners.push_back({.position = Vec3(static_cast<float>(v[0]), static_cast<float>(v[1]),
                                                    static_cast<float>(v[2])),
                                   .u = static_cast<float>(face.textureU[i] + face.textureDeltaU) /
                                        static_cast<float>(size->x),
                                   .v = static_cast<float>(face.textureV[i] + face.textureDeltaV) /
                                        static_cast<float>(size->y)});
            }
            builder.addPolygon(face.texture, corners, 0.0f, 0);
        }
    }
    return builder.finish(animations);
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

std::optional<MapStart> partyStart(std::span<const data::BlvDecoration> decorations) {
    constexpr std::string_view kPartyStart = "party start";
    const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
    for (const auto& decoration : decorations) {
        if (std::ranges::equal(decoration.name, kPartyStart, {}, lower)) {
            return MapStart{.position = {static_cast<float>(decoration.position[0]),
                                         static_cast<float>(decoration.position[1]),
                                         static_cast<float>(decoration.position[2])},
                            .yaw = static_cast<float>(decoration.rotation) * 2.0f *
                                   std::numbers::pi_v<float> / kAngleUnitsPerTurn};
        }
    }
    return std::nullopt;
}

} // namespace mm6r::assets
