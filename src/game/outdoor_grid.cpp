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
    const float inside = travel.edge - travel.arrivalInset;
    if (step == 0) {
        return std::clamp(coordinate, -inside, inside);
    }
    return step > 0 ? -inside : inside;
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

bool overWater(const data::OdmMap& map, const data::TileTable& tiles, Vec3 position) {
    constexpr auto kCells = static_cast<float>(data::kOdmCells);
    constexpr auto kCellSize = static_cast<float>(data::kOdmCellSize);
    const float column = std::floor((position.x + kOutdoorHalfSize) / kCellSize);
    const float row = std::floor((kOutdoorHalfSize - position.y) / kCellSize);
    if (column < 0.0f || column >= kCells || row < 0.0f || row >= kCells) {
        return false;
    }
    const auto cell = (static_cast<std::size_t>(row) * data::kOdmCells) + static_cast<std::size_t>(column);
    if (cell >= map.tiles.size()) {
        return false;
    }
    const std::size_t tile = data::terrainTileIndex(map, map.tiles[cell]);
    const auto entries = tiles.entries();
    return tile < entries.size() && entries[tile].water();
}

Vec3 arrivalPosition(Vec3 position, GridStep step, const rules::Travel& travel) {
    return {axisArrival(position.x, step.east, travel), axisArrival(position.y, step.north, travel),
            position.z};
}

} // namespace mm6r::game
