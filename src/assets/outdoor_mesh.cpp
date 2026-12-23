#include "mm6r/assets/outdoor_mesh.h"

#include "mm6r/assets/indoor_sprites.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "mesh_builder.h"

namespace mm6r::assets {

namespace {

// Whether `a` and `b` are one name, the letter case aside.
bool sameName(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
    });
}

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

Vec3 terrainNormal(const data::OdmMap& map, std::size_t row, std::size_t column) {
    const std::size_t last = data::kOdmCells - 1;
    const auto height = [&map](std::size_t r, std::size_t c) { return terrainCorner(map, r, c).z; };
    const std::size_t west = column > 0 ? column - 1 : column;
    const std::size_t east = column < last ? column + 1 : column;
    const std::size_t north = row > 0 ? row - 1 : row;
    const std::size_t south = row < last ? row + 1 : row;
    const auto cell = static_cast<float>(data::kOdmCellSize);
    // Rows run to the south (-y), columns to the east (+x).
    const float dx = (height(row, east) - height(row, west)) / (static_cast<float>(east - west) * cell);
    const float dy =
        (height(north, column) - height(south, column)) / (static_cast<float>(south - north) * cell);
    return glm::normalize(Vec3(-dx, -dy, 1.0f));
}

WorldMesh buildOutdoorMesh(const data::OdmMap& map, const data::TileTable& tiles,
                           const TextureSizeLookup& textureSize, const data::TextureFrameTable* animations) {
    MeshBuilder builder(textureSize);
    const auto entries = tiles.entries();

    // The texture a cell is drawn with, empty for none.
    const auto cellTexture = [&](std::size_t row, std::size_t column) -> std::string_view {
        const std::size_t cell = (row * data::kOdmCells) + column;
        if (row + 1 >= data::kOdmCells || column + 1 >= data::kOdmCells || cell >= map.tiles.size()) {
            return {};
        }
        const std::size_t tile = data::terrainTileIndex(map, map.tiles[cell]);
        if (tile >= entries.size() || !builder.textureSize(entries[tile].texture)) {
            return {};
        }
        return entries[tile].texture;
    };
    // Whether a cell of `texture` has a cell of another texture beside it.
    const auto besideOther = [&](std::size_t row, std::size_t column, std::string_view texture) {
        const std::array<std::string_view, 4> next{
            row > 0 ? cellTexture(row - 1, column) : std::string_view{}, cellTexture(row + 1, column),
            column > 0 ? cellTexture(row, column - 1) : std::string_view{}, cellTexture(row, column + 1)};
        return std::ranges::any_of(
            next, [texture](std::string_view other) { return !other.empty() && !sameName(other, texture); });
    };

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
            const auto corner = [&map](std::size_t r, std::size_t c, float u, float v) {
                return MeshBuilder::Corner{
                    .position = terrainCorner(map, r, c), .u = u, .v = v, .normal = terrainNormal(map, r, c)};
            };
            const std::array<MeshBuilder::Corner, 4> corners{{
                corner(row, column, 0.0f, 0.0f),
                corner(row, column + 1, 1.0f, 0.0f),
                corner(row + 1, column + 1, 1.0f, 1.0f),
                corner(row + 1, column, 0.0f, 1.0f),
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
                builder.addPolygon(desc.texture, corners, 0.0f, 0,
                                   {.terrain = true, .held = besideOther(row, column, desc.texture)});
            }
        }
    }

    // Buildings. The faces of the water tiles' textures are water as the
    // sea is: wells, fountains, ponds (the data marks them by nothing else).
    const auto isWater = [&entries](std::string_view texture) {
        return std::ranges::any_of(entries, [texture](const data::TileDesc& tile) {
            return tile.water() && !tile.texture.empty() && sameName(tile.texture, texture);
        });
    };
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
            // The face's plane (16.16) lights it from the sun's side.
            constexpr float kFixed = 65536.0f;
            const Vec4 facing(static_cast<float>(face.normal[0]) / kFixed,
                              static_cast<float>(face.normal[1]) / kFixed,
                              static_cast<float>(face.normal[2]) / kFixed, 0.0f);
            builder.addPolygon(face.texture, corners, 0.0f, 0, {.water = isWater(face.texture)}, false,
                               facing);
        }
    }
    return builder.finish(animations);
}

namespace {

// How far each point of a grid `side` points square over the terrain lies
// from the land (`toLand`) or from the water, up to `most` (landDistance).
std::vector<float> shoreDistance(const data::OdmMap& map, const data::TileTable& tiles, std::size_t side,
                                 float most, const ShoreLand& shore, std::span<const Vec3> islets,
                                 bool toLand) {
    std::vector<float> out(side * side, most);
    if (side == 0) {
        return out;
    }
    const auto entries = tiles.entries();
    // At `row`, `column` (in cells, with their fractions).
    const auto land = [&](double row, double column) {
        const auto r = static_cast<std::size_t>(row);
        const auto c = static_cast<std::size_t>(column);
        if (r + 1 >= data::kOdmCells || c + 1 >= data::kOdmCells) {
            return false;
        }
        const std::size_t cell = (r * data::kOdmCells) + c;
        if (cell >= map.tiles.size()) {
            return false;
        }
        const std::size_t tile = data::terrainTileIndex(map, map.tiles[cell]);
        if (tile >= entries.size() || entries[tile].water()) {
            return false;
        }
        if (entries[tile].overWater()) {
            return shore && shore(tile, static_cast<float>(column - static_cast<double>(c)),
                                  static_cast<float>(row - static_cast<double>(r)));
        }
        return true;
    };
    // The land's points, then the distance spread over the grid both ways
    // (a chamfer: a step across, a diagonal step).
    const double across = static_cast<double>(data::kOdmCells) / static_cast<double>(side);
    for (std::size_t r = 0; r < side; ++r) {
        for (std::size_t c = 0; c < side; ++c) {
            if (land((static_cast<double>(r) + 0.5) * across, (static_cast<double>(c) + 0.5) * across) ==
                toLand) {
                out[(r * side) + c] = 0.0f;
            }
        }
    }
    const auto step = static_cast<float>(across * static_cast<double>(data::kOdmCellSize));
    // The islets' points are land.
    const double half = static_cast<double>(data::kOdmCells) / 2.0;
    for (const Vec3 islet : islets) {
        // The point (r, c) lies at ((c + 0.5) across - half, half - (r + 0.5) across) cells.
        const double column = (static_cast<double>(islet.x) / data::kOdmCellSize) + half;
        const double row = half - (static_cast<double>(islet.y) / data::kOdmCellSize);
        const double reach = static_cast<double>(islet.z) / data::kOdmCellSize / across;
        const double middleC = (column / across) - 0.5;
        const double middleR = (row / across) - 0.5;
        const auto lowR = static_cast<std::ptrdiff_t>(std::floor(middleR - reach));
        const auto lowC = static_cast<std::ptrdiff_t>(std::floor(middleC - reach));
        const auto highR = static_cast<std::ptrdiff_t>(std::ceil(middleR + reach));
        const auto highC = static_cast<std::ptrdiff_t>(std::ceil(middleC + reach));
        for (std::ptrdiff_t r = std::max<std::ptrdiff_t>(lowR, 0);
             r <= std::min(highR, static_cast<std::ptrdiff_t>(side) - 1); ++r) {
            for (std::ptrdiff_t c = std::max<std::ptrdiff_t>(lowC, 0);
                 c <= std::min(highC, static_cast<std::ptrdiff_t>(side) - 1); ++c) {
                const double dr = static_cast<double>(r) - middleR;
                const double dc = static_cast<double>(c) - middleC;
                if ((dr * dr) + (dc * dc) <= reach * reach) {
                    out[(static_cast<std::size_t>(r) * side) + static_cast<std::size_t>(c)] =
                        toLand ? 0.0f : most;
                }
            }
        }
    }
    const float diagonal = step * std::numbers::sqrt2_v<float>;
    const auto at = [&](std::size_t r, std::size_t c) -> float& { return out[(r * side) + c]; };
    for (std::size_t r = 0; r < side; ++r) {
        for (std::size_t c = 0; c < side; ++c) {
            float& here = at(r, c);
            if (c > 0) {
                here = std::min(here, at(r, c - 1) + step);
            }
            if (r > 0) {
                here = std::min(here, at(r - 1, c) + step);
                if (c > 0) {
                    here = std::min(here, at(r - 1, c - 1) + diagonal);
                }
                if (c + 1 < side) {
                    here = std::min(here, at(r - 1, c + 1) + diagonal);
                }
            }
        }
    }
    for (std::size_t r = side; r-- > 0;) {
        for (std::size_t c = side; c-- > 0;) {
            float& here = at(r, c);
            if (c + 1 < side) {
                here = std::min(here, at(r, c + 1) + step);
            }
            if (r + 1 < side) {
                here = std::min(here, at(r + 1, c) + step);
                if (c + 1 < side) {
                    here = std::min(here, at(r + 1, c + 1) + diagonal);
                }
                if (c > 0) {
                    here = std::min(here, at(r + 1, c - 1) + diagonal);
                }
            }
        }
    }
    return out;
}

} // namespace

std::vector<float> landDistance(const data::OdmMap& map, const data::TileTable& tiles, std::size_t side,
                                float most, const ShoreLand& shore, std::span<const Vec3> islets) {
    return shoreDistance(map, tiles, side, most, shore, islets, true);
}

std::vector<float> waterDistance(const data::OdmMap& map, const data::TileTable& tiles, std::size_t side,
                                 float most, const ShoreLand& shore, std::span<const Vec3> islets) {
    return shoreDistance(map, tiles, side, most, shore, islets, false);
}

std::vector<float> openWater(std::span<const float> distance, std::size_t side, std::size_t reach) {
    if (side == 0 || distance.size() != side * side) {
        return {};
    }
    // The greatest within a square, along the rows, then down the columns.
    std::vector<float> rows(distance.size());
    for (std::size_t r = 0; r < side; ++r) {
        for (std::size_t c = 0; c < side; ++c) {
            const std::size_t from = c > reach ? c - reach : 0;
            const std::size_t to = std::min(side - 1, c + reach);
            float most = 0.0f;
            for (std::size_t k = from; k <= to; ++k) {
                most = std::max(most, distance[(r * side) + k]);
            }
            rows[(r * side) + c] = most;
        }
    }
    std::vector<float> out(distance.size());
    for (std::size_t c = 0; c < side; ++c) {
        for (std::size_t r = 0; r < side; ++r) {
            const std::size_t from = r > reach ? r - reach : 0;
            const std::size_t to = std::min(side - 1, r + reach);
            float most = 0.0f;
            for (std::size_t k = from; k <= to; ++k) {
                most = std::max(most, rows[(k * side) + c]);
            }
            out[(r * side) + c] = most;
        }
    }
    return out;
}

std::vector<Vec2> riverFlow(std::span<const float> distance, std::span<const float> open, std::size_t side,
                            float sea) {
    const std::size_t count = side * side;
    std::vector<Vec2> flow(count, Vec2(0.0f));
    if (side == 0 || distance.size() != count || open.size() != count) {
        return flow;
    }
    // The way along the water to the open water, in steps, from it outwards.
    constexpr int kNone = -1;
    std::vector<int> way(count, kNone);
    std::vector<std::size_t> next;
    for (std::size_t i = 0; i < count; ++i) {
        if (distance[i] > 0.0f && open[i] >= sea) {
            way[i] = 0;
            next.push_back(i);
        }
    }
    const auto side64 = static_cast<std::ptrdiff_t>(side);
    for (std::size_t head = 0; head < next.size(); ++head) {
        const std::size_t here = next[head];
        const auto r = static_cast<std::ptrdiff_t>(here / side);
        const auto c = static_cast<std::ptrdiff_t>(here % side);
        for (std::ptrdiff_t dr = -1; dr <= 1; ++dr) {
            for (std::ptrdiff_t dc = -1; dc <= 1; ++dc) {
                const std::ptrdiff_t nr = r + dr;
                const std::ptrdiff_t nc = c + dc;
                if ((dr == 0 && dc == 0) || nr < 0 || nc < 0 || nr >= side64 || nc >= side64) {
                    continue;
                }
                const auto there = static_cast<std::size_t>((nr * side64) + nc);
                if (way[there] == kNone && distance[there] > 0.0f) {
                    way[there] = way[here] + 1;
                    next.push_back(there);
                }
            }
        }
    }
    // Down the way: against its rise across the neighbours that have one.
    const auto step = [&](std::ptrdiff_t r, std::ptrdiff_t c) -> std::optional<int> {
        if (r < 0 || c < 0 || r >= side64 || c >= side64) {
            return std::nullopt;
        }
        const int value = way[static_cast<std::size_t>((r * side64) + c)];
        return value == kNone ? std::nullopt : std::optional<int>(value);
    };
    std::vector<Vec2> raw(count, Vec2(0.0f));
    for (std::ptrdiff_t r = 0; r < side64; ++r) {
        for (std::ptrdiff_t c = 0; c < side64; ++c) {
            const int here = way[static_cast<std::size_t>((r * side64) + c)];
            if (here <= 0) {
                continue;
            }
            Vec2 down(0.0f);
            for (std::ptrdiff_t dr = -1; dr <= 1; ++dr) {
                for (std::ptrdiff_t dc = -1; dc <= 1; ++dc) {
                    if (const auto there = step(r + dr, c + dc); there && *there < here) {
                        // East is +column, north is -row.
                        down += glm::normalize(Vec2(static_cast<float>(dc), static_cast<float>(-dr))) *
                                static_cast<float>(here - *there);
                    }
                }
            }
            raw[static_cast<std::size_t>((r * side64) + c)] = down;
        }
    }
    // Smoothed over the river's points about, so that it bends with its banks.
    constexpr std::ptrdiff_t kSmooth = 2;
    for (std::ptrdiff_t r = 0; r < side64; ++r) {
        for (std::ptrdiff_t c = 0; c < side64; ++c) {
            const auto index = static_cast<std::size_t>((r * side64) + c);
            if (way[index] <= 0) {
                continue;
            }
            Vec2 sum(0.0f);
            for (std::ptrdiff_t dr = -kSmooth; dr <= kSmooth; ++dr) {
                for (std::ptrdiff_t dc = -kSmooth; dc <= kSmooth; ++dc) {
                    const std::ptrdiff_t nr = r + dr;
                    const std::ptrdiff_t nc = c + dc;
                    if (nr >= 0 && nc >= 0 && nr < side64 && nc < side64) {
                        sum += raw[static_cast<std::size_t>((nr * side64) + nc)];
                    }
                }
            }
            const float length = glm::length(sum);
            flow[index] = length > 0.0001f ? sum / length : Vec2(0.0f);
        }
    }
    return flow;
}

std::optional<float> modelWaterUnder(const data::OdmMap& map, const data::TileTable& tiles, Vec2 at,
                                     float highest) {
    const auto entries = tiles.entries();
    std::optional<float> found;
    for (const auto& model : map.models) {
        for (const auto& face : model.faces) {
            if (face.vertices.size() < 3 || face.invisible()) {
                continue;
            }
            const bool water = std::ranges::any_of(entries, [&face](const data::TileDesc& tile) {
                return tile.water() && !tile.texture.empty() && sameName(tile.texture, face.texture);
            });
            if (!water) {
                continue;
            }
            // Within its outline seen from above (a crossing count), and its
            // height there from its plane.
            bool inside = false;
            const std::size_t count = face.vertices.size();
            for (std::size_t i = 0, j = count - 1; i < count; j = i++) {
                const auto& a = model.vertices[face.vertices[i]];
                const auto& b = model.vertices[face.vertices[j]];
                const auto ay = static_cast<float>(a[1]);
                const auto by = static_cast<float>(b[1]);
                if ((ay > at.y) != (by > at.y)) {
                    const float cross = static_cast<float>(a[0]) +
                                        (((at.y - ay) / (by - ay)) * static_cast<float>(b[0] - a[0]));
                    if (at.x < cross) {
                        inside = !inside;
                    }
                }
            }
            if (!inside) {
                continue;
            }
            constexpr float kFixed = 65536.0f;
            const float nz = static_cast<float>(face.normal[2]) / kFixed;
            if (std::abs(nz) < 0.5f) {
                continue; // not lying flat
            }
            const auto& v = model.vertices[face.vertices[0]];
            const float nx = static_cast<float>(face.normal[0]) / kFixed;
            const float ny = static_cast<float>(face.normal[1]) / kFixed;
            const float height =
                static_cast<float>(v[2]) -
                (((nx * (at.x - static_cast<float>(v[0]))) + (ny * (at.y - static_cast<float>(v[1])))) / nz);
            if (height <= highest && (!found || height > *found)) {
                found = height;
            }
        }
    }
    return found;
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
