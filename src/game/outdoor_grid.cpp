#include "mm6r/game/outdoor_grid.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace mm6r::game {

namespace {

constexpr char kFirstColumn = 'a';
constexpr char kLastColumn = 'e';
constexpr char kFirstRow = '1'; // the north
constexpr char kLastRow = '3';

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

int axisOut(float coordinate, float edge) {
    if (coordinate > edge) {
        return 1;
    }
    return coordinate < -edge ? -1 : 0;
}

float axisArrival(float coordinate, int step, const rules::Travel& travel) {
    return coordinate - (static_cast<float>(step) * travel.wrap);
}

} // namespace

std::optional<std::string> neighbourMap(std::string_view file, GridStep step) {
    std::string name(file);
    std::ranges::transform(name, name.begin(), lowerAscii);
    // out<column><row>.odm
    if (name.size() != 9 || !name.starts_with("out") || !name.ends_with(".odm")) {
        return std::nullopt;
    }
    const int column = name[3] + step.east;
    const int row = name[4] - step.north;
    if (name[3] < kFirstColumn || name[3] > kLastColumn || name[4] < kFirstRow || name[4] > kLastRow ||
        column < kFirstColumn || column > kLastColumn || row < kFirstRow || row > kLastRow) {
        return std::nullopt;
    }
    name[3] = static_cast<char>(column);
    name[4] = static_cast<char>(row);
    return name;
}

std::optional<GridStep> stepOut(Vec3 position, float edge) {
    const GridStep step{.east = axisOut(position.x, edge), .north = axisOut(position.y, edge)};
    if (step == GridStep{}) {
        return std::nullopt;
    }
    return step;
}

namespace {

// The tile of the terrain cell under `position`; null outside the map or
// for a map without terrain.
const data::TileDesc* tileUnder(const data::OdmMap& map, const data::TileTable& tiles, Vec3 position) {
    constexpr auto kCells = static_cast<float>(data::kOdmCells);
    constexpr auto kCellSize = static_cast<float>(data::kOdmCellSize);
    const float column = std::floor((position.x + kOutdoorHalfSize) / kCellSize);
    const float row = std::floor((kOutdoorHalfSize - position.y) / kCellSize);
    if (column < 0.0f || column >= kCells || row < 0.0f || row >= kCells) {
        return nullptr;
    }
    const auto cell = (static_cast<std::size_t>(row) * data::kOdmCells) + static_cast<std::size_t>(column);
    if (cell >= map.tiles.size()) {
        return nullptr;
    }
    const std::size_t tile = data::terrainTileIndex(map, map.tiles[cell]);
    const auto entries = tiles.entries();
    return tile < entries.size() ? &entries[tile] : nullptr;
}

} // namespace

bool overWater(const data::OdmMap& map, const data::TileTable& tiles, Vec3 position) {
    const auto* tile = tileUnder(map, tiles, position);
    return tile != nullptr && tile->water();
}

std::optional<std::uint16_t> tileSetUnder(const data::OdmMap& map, const data::TileTable& tiles,
                                          Vec3 position) {
    const auto* tile = tileUnder(map, tiles, position);
    return tile != nullptr ? std::optional(tile->tileSet) : std::nullopt;
}

std::optional<std::uint16_t> stepTileSet(const data::OdmMap& map, const data::TileTable& tiles,
                                         Vec3 position) {
    constexpr std::uint8_t kFirstGrouped = 90;
    constexpr std::size_t kGroupSize = 36;
    constexpr auto kCells = static_cast<float>(data::kOdmCells);
    constexpr auto kCellSize = static_cast<float>(data::kOdmCellSize);
    const float column = std::floor((position.x + kOutdoorHalfSize) / kCellSize);
    const float row = std::floor((kOutdoorHalfSize - position.y) / kCellSize);
    if (column < 0.0f || column >= kCells || row < 0.0f || row >= kCells) {
        return std::nullopt;
    }
    const auto cell = (static_cast<std::size_t>(row) * data::kOdmCells) + static_cast<std::size_t>(column);
    if (cell >= map.tiles.size() || map.tiles[cell] < kFirstGrouped) {
        return std::nullopt;
    }
    const std::size_t group =
        std::min((map.tiles[cell] - std::size_t{kFirstGrouped}) / kGroupSize, map.tileGroups.size() - 1);
    const std::size_t first = map.tileGroups[group][1];
    const auto entries = tiles.entries();
    return first < entries.size() ? std::optional(entries[first].tileSet) : std::nullopt;
}

Vec3 arrivalPosition(Vec3 position, GridStep step, const rules::Travel& travel) {
    return {axisArrival(position.x, step.east, travel), axisArrival(position.y, step.north, travel),
            position.z};
}

} // namespace mm6r::game
