#include "mm6r/game/party_motion.h"

#include "mm6r/game/outdoor_grid.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace mm6r::game {

float stepParty(PartyBody& body, const MotionInput& input, const rules::Movement& movement, float seconds,
                const Surroundings& around) {
    Placement& at = body.placement;
    at.yaw += std::clamp(input.turn, -1.0f, 1.0f) * movement.turnRate * seconds;

    // Forward along the yaw, right a quarter turn clockwise of it.
    Vec2 move{std::clamp(input.forward, -1.0f, 1.0f), std::clamp(input.strafe, -1.0f, 1.0f)};
    if (const float length = std::hypot(move.x, move.y); length > 1.0f) {
        move /= length;
    }
    const Vec2 ahead{std::cos(at.yaw), std::sin(at.yaw)};
    const Vec2 right{ahead.y, -ahead.x};
    const Vec2 step = ((ahead * move.x) + (right * move.y)) * (movement.speed * seconds);
    const Vec3 from = at.position;
    at.position.x += step.x;
    at.position.y += step.y;
    if (around.pushOut) {
        at.position = around.pushOut(at.position);
    }

    std::optional<Ground> floor = around.ground(at.position);
    // A rise higher than a step stops the party, and so does terrain too
    // steep to walk up; it may still walk down it.
    const bool tooHigh = floor && floor->height > from.z + movement.stepHeight;
    const bool tooSteep = body.onGround && floor && floor->steep && floor->height > from.z;
    // Walking, the edge of water stops the party as an invisible wall.
    const auto intoWater = [&] {
        if (!body.onGround || !floor || !floor->water) {
            return false;
        }
        const auto under = around.ground(from);
        return !under || !under->water;
    };
    // Where the ceiling would not leave room for the party standing there.
    const auto tooLow = [&] {
        if (!around.ceiling) {
            return false;
        }
        const auto ceiling = around.ceiling(at.position);
        const float feet = floor && body.onGround ? floor->height : at.position.z;
        return ceiling && *ceiling < feet + movement.height;
    };
    if (tooHigh || tooSteep || intoWater() || tooLow()) {
        at.position.x = from.x;
        at.position.y = from.y;
        floor = around.ground(at.position);
    }
    const float moved = std::hypot(at.position.x - from.x, at.position.y - from.y);

    if (body.onGround) {
        if (input.jump) {
            body.onGround = false;
            body.verticalSpeed = movement.jumpSpeed;
        } else if (!floor) {
            return 0.0f;
        } else if (at.position.z - floor->height > moved) {
            // The ground drops away faster than a 45-degree slope: a ledge.
            body.onGround = false;
            body.verticalSpeed = 0.0f;
        } else {
            at.position.z = floor->height;
            return 0.0f;
        }
    }

    body.verticalSpeed -= movement.gravity * seconds;
    at.position.z += body.verticalSpeed * seconds;
    if (body.verticalSpeed > 0.0f && around.ceiling) {
        if (const auto ceiling = around.ceiling(from);
            ceiling && at.position.z + movement.height > *ceiling) {
            at.position.z = std::max(from.z, *ceiling - movement.height); // the head hits it
            body.verticalSpeed = 0.0f;
        }
    }
    if (floor && at.position.z <= floor->height) {
        const float landed = -body.verticalSpeed;
        at.position.z = floor->height;
        body.verticalSpeed = 0.0f;
        body.onGround = true;
        return std::max(landed, 0.0f);
    }
    return 0.0f;
}

namespace {

// The terrain under (x, y): its height and its gradient (rise per unit east
// and north), on the triangle the point is in.
struct TerrainPoint {
    float height = 0.0f;
    Vec2 gradient{0.0f};
};

TerrainPoint terrainAt(const data::OdmMap& map, Vec3 position) {
    constexpr auto kCells = static_cast<float>(data::kOdmCells);
    constexpr auto kCellSize = static_cast<float>(data::kOdmCellSize);
    if (map.heights.size() < data::kOdmCells * data::kOdmCells) {
        return {};
    }
    // Corner coordinates: column from the west, row from the north.
    const float column = std::clamp((position.x / kCellSize) + (kCells / 2.0f), 0.0f, kCells - 1.0f);
    const float row = std::clamp((kCells / 2.0f) - (position.y / kCellSize), 0.0f, kCells - 1.0f);
    const auto c = std::min(static_cast<std::size_t>(column), data::kOdmCells - 2);
    const auto r = std::min(static_cast<std::size_t>(row), data::kOdmCells - 2);
    const float u = column - static_cast<float>(c); // east within the cell
    const float v = row - static_cast<float>(r);    // south within the cell
    const auto height = [&map](std::size_t cornerRow, std::size_t cornerColumn) {
        return static_cast<float>(map.heights[(cornerRow * data::kOdmCells) + cornerColumn]) *
               static_cast<float>(data::kOdmHeightScale);
    };
    const float northWest = height(r, c);
    const float northEast = height(r, c + 1);
    const float southEast = height(r + 1, c + 1);
    const float southWest = height(r + 1, c);
    if (u >= v) { // the north-east triangle
        return {.height = northWest + (u * (northEast - northWest)) + (v * (southEast - northEast)),
                .gradient = Vec2(northEast - northWest, northEast - southEast) / kCellSize};
    }
    return {.height = northWest + (v * (southWest - northWest)) + (u * (southEast - southWest)),
            .gradient = Vec2(southEast - southWest, northWest - southWest) / kCellSize};
}

} // namespace

float terrainHeight(const data::OdmMap& map, Vec3 position) {
    return terrainAt(map, position).height;
}

bool terrainSteeperThan(const data::OdmMap& map, Vec3 position, float maxSlope) {
    const Vec2 gradient = terrainAt(map, position).gradient;
    return std::hypot(gradient.x, gradient.y) > std::tan(maxSlope);
}

Surroundings outdoorSurroundings(const data::OdmMap& map, const data::TileTable& tiles,
                                 const Collider& collider, const rules::Movement& movement) {
    return {.ground = [&map, &tiles, &collider, &movement](Vec3 feet) -> std::optional<Ground> {
                Ground ground{.height = terrainHeight(map, feet),
                              .steep = terrainSteeperThan(map, feet, movement.maxSlope),
                              .water = overWater(map, tiles, feet)};
                if (const auto floor = collider.floorUnder(feet, feet.z + movement.stepHeight);
                    floor && *floor >= ground.height) {
                    ground = {.height = *floor, .steep = false, .water = false};
                }
                return ground;
            },
            .pushOut =
                [&collider, &movement](Vec3 feet) {
                    return collider.pushOut(feet, movement.radius, movement.height, movement.stepHeight);
                },
            .ceiling = [&collider](Vec3 feet) { return collider.ceilingAbove(feet, feet.z); }};
}

Surroundings indoorSurroundings(const Collider& collider, const rules::Movement& movement) {
    return {.ground = [&collider, &movement](Vec3 feet) -> std::optional<Ground> {
                if (const auto floor = collider.floorUnder(feet, feet.z + movement.stepHeight)) {
                    return Ground{.height = *floor, .steep = false, .water = false};
                }
                return std::nullopt;
            },
            .pushOut =
                [&collider, &movement](Vec3 feet) {
                    return collider.pushOut(feet, movement.radius, movement.height, movement.stepHeight);
                },
            .ceiling = [&collider](Vec3 feet) { return collider.ceilingAbove(feet, feet.z); }};
}

Surroundings surroundingsOf(const World& world, const rules::Movement& movement) {
    if (const data::OutdoorMapFiles* map = world.outdoor()) {
        return outdoorSurroundings(map->geometry, world.tiles(), world.collider(), movement);
    }
    if (world.indoor() != nullptr) {
        return indoorSurroundings(world.collider(), movement);
    }
    return {.ground = [](Vec3) { return std::optional<Ground>(); }, .pushOut = {}, .ceiling = {}};
}

} // namespace mm6r::game
