#include "mm6r/game/party_motion.h"

#include "mm6r/game/outdoor_grid.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

namespace mm6r::game {

float stepParty(PartyBody& body, const MotionInput& input, const rules::Movement& movement, float seconds,
                const Surroundings& around) {
    Placement& at = body.placement;
    // Running turns and goes forward faster; back and to the side it walks
    // (read from the exe; turning by the time, not by the frame as there).
    const float running = input.run ? movement.runFactor : 1.0f;
    at.yaw += std::clamp(input.turn, -1.0f, 1.0f) * movement.turnRate * running * seconds;

    // Flight: Fly gone or the land key ends it; the land key lets the party
    // down unhurt (the exe's). Up from anywhere or down in the air by the
    // keys, or by the jump pressed again in the air when asked (jumpFlies,
    // the user's design over the exe's keys), it flies.
    const bool canFly = input.fly && movement.flyRunFactor > 0.0f;
    if (!canFly || input.land) {
        body.softLanding = body.softLanding || (body.flying && input.land);
        body.flying = false;
    }
    if (body.onGround) {
        body.softLanding = false;
    }
    const bool jumped = input.jump && !body.jumpDown;
    body.jumpDown = input.jump;
    if (body.onGround || !input.jump) {
        body.jumpRising = false;
    } else if (canFly && input.jumpFlies && !input.land && jumped) {
        body.jumpRising = true;
    }
    float rise = canFly && !input.land ? std::clamp(input.rise, -1.0f, 1.0f) : 0.0f;
    if (canFly && input.jumpFlies && !input.land && body.jumpRising) {
        rise = 1.0f;
    }
    if (rise > 0.0f || (rise < 0.0f && !body.onGround)) {
        body.flying = true;
        body.onGround = false;
        body.verticalSpeed = 0.0f;
    }

    // Forward along the yaw, right a quarter turn clockwise of it; each key
    // adds its own (the exe's: no less fast diagonally).
    const float forward = std::clamp(input.forward, -1.0f, 1.0f);
    const float strafe = std::clamp(input.strafe, -1.0f, 1.0f);
    const Vec2 ahead{std::cos(at.yaw), std::sin(at.yaw)};
    const Vec2 right{ahead.y, -ahead.x};
    const Vec3 from = at.position;
    const auto under = around.ground(from);
    if (under) {
        body.lastOverFloor = from;
    }
    const bool sliding = body.onGround && under && under->steep;
    // On a steep slope the party walks, running or not (the exe's); back and
    // to the side it runs only with the knob.
    const float gait = sliding ? 1.0f : running;
    const float sideGait = movement.runsAllWays ? gait : 1.0f;
    const float aheadSpeed = forward > 0.0f ? forward * movement.speed * gait
                                            : forward * movement.speed * movement.backFactor * sideGait;
    Vec2 velocity =
        (ahead * aheadSpeed) + (right * (strafe * movement.speed * movement.strafeFactor * sideGait));
    // In flight the party goes as fast every way, up and down too, the ways
    // asked for adding up to no faster than one (the user's rule), running
    // 4 times the walk (the exe's, forward and back); in free look forward is
    // the way the view looks (the user's design).
    float flightRise = 0.0f;
    if (body.flying) {
        const float pitch = input.pitch ? *input.pitch : 0.0f;
        Vec3 way = (Vec3(ahead * std::cos(pitch), std::sin(pitch)) * forward) + (Vec3(right, 0.0f) * strafe) +
                   (Vec3(0.0f, 0.0f, 1.0f) * rise);
        if (const float length = glm::length(way); length > 1.0f) {
            way /= length;
        }
        way *= movement.speed * (input.run ? movement.flyRunFactor : 1.0f);
        velocity = Vec2(way.x, way.y);
        flightRise = way.z;
    }
    if (body.onGround) {
        body.highest = from.z;
    }
    // On a steep slope the party slides: it is pulled down, so that it walks
    // up no slope steeper than the steepest climb, and what of its motion goes
    // into the slope turns along it (read from the exe, the pull fixed).
    if (sliding) {
        Vec3 slide(velocity.x, velocity.y,
                   body.verticalSpeed - (movement.speed / std::tan(movement.steepestClimb)));
        slide += under->normal * std::abs(glm::dot(slide, under->normal));
        velocity = {slide.x, slide.y};
        body.verticalSpeed = slide.z;
    } else if (body.onGround) {
        body.verticalSpeed = 0.0f;
    }
    const Vec2 step = velocity * seconds;
    // Onto steep terrain higher than it rises to this step the party does not
    // go, east-west and north-south apart; with both refused it goes where
    // the whole step leads if the terrain there is steep and not higher (the
    // exe's; a unit of give for the party on the very slope). Only how far it
    // rises counts: sinking as it slides, the exe refuses a way along the
    // slope or not by the length of the frame, which we do not keep.
    const float rises = from.z + std::max(0.0f, body.verticalSpeed * seconds);
    const auto steepAbove = [&](Vec2 to) {
        const auto there = around.ground(Vec3(to.x, to.y, rises));
        return there && there->steep && there->height > rises + 1.0f;
    };
    const bool alongX = !steepAbove({from.x + step.x, from.y});
    const bool alongY = !steepAbove({from.x, from.y + step.y});
    const bool whole = !alongX && !alongY && [&] {
        const auto there = around.ground(Vec3(from.x + step.x, from.y + step.y, rises));
        return there && there->steep && there->height <= rises + 1.0f;
    }();
    at.position.x += alongX || whole ? step.x : 0.0f;
    at.position.y += alongY || whole ? step.y : 0.0f;
    // Into a monster it touches the party does not go, nor slides round it
    // (the exe's): only away from it.
    if (around.blocked && around.blocked(from, at.position)) {
        at.position.x = from.x;
        at.position.y = from.y;
    }
    const Vec3 stepped = at.position;
    if (around.pushOut) {
        at.position = around.pushOut(at.position);
    }

    std::optional<Ground> floor = around.ground(at.position);
    // Wedged where the walls would push it off every floor, the party may go
    // unpushed any way that is no deeper into them: else it is stuck there.
    if (!floor && under && around.pushOut) {
        const auto depth = [&](Vec3 feet) { return glm::length(around.pushOut(feet) - feet); };
        if (const auto there = around.ground(stepped); there && depth(stepped) <= depth(from)) {
            at.position = stepped;
            floor = there;
        }
    }
    // A rise higher than a step stops the party.
    const bool tooHigh = floor && floor->height > from.z + movement.stepHeight;
    // Nor does it go where a floor would cut through it, higher than a step
    // over its feet and lower than its top, as it was not where it stood: a
    // wall no higher than a step over its feet does not hold it off (it is
    // walked up), but falling down a shaft past the top of its wall the party
    // has no floor there to walk up onto, and the floor beyond the wall is
    // over its feet by more than a step once it gets there (the rim of the
    // pits of the Hall of the Fire Lord; our fix: it went under the rim).
    const auto cutBy = [&](Vec3 feet) {
        const float reach = movement.height - movement.ceilingGive - movement.stepHeight;
        const auto within = around.ground(Vec3(feet.x, feet.y, feet.z + reach));
        return within && within->height > feet.z + movement.stepHeight + 1.0f;
    };
    const bool intoFloor = !body.flying && cutBy(at.position) && !cutBy(from);
    // Walking, the edge of water stops the party as an invisible wall, but
    // with Water Walk (read from the exe).
    const auto intoWater = [&] {
        if (input.waterWalk || !body.onGround || !floor || !floor->water) {
            return false;
        }
        const auto under = around.ground(from);
        return !under || !under->water;
    };
    // Off every floor the party does not go (read from the exe,
    // 0x4647ee-0x464830): it would fall out of the map.
    const bool offFloor = !floor && under;
    // Where the ceiling would not leave room for the party standing there
    // (but for the give of its rounded top, the exe's).
    const auto tooLow = [&] {
        if (!around.ceiling) {
            return false;
        }
        // Over the ground where it would stand: the ceiling of that floor's
        // sector (Collider::ceilingAbove), not of one below it.
        const float feet = floor && body.onGround ? floor->height : at.position.z;
        const auto ceiling = around.ceiling(Vec3(at.position.x, at.position.y, feet));
        return ceiling && *ceiling < feet + movement.height - movement.ceilingGive;
    };
    if (tooHigh || intoFloor || offFloor || intoWater() || tooLow()) {
        at.position.x = from.x;
        at.position.y = from.y;
        // Kept from a floor's cut, out of the walls it is in where it stood
        // (the shaft's wall it fell past the top of, now higher than a step
        // over its feet), lest the next step take its middle through it.
        if (intoFloor && around.pushOut) {
            const Vec3 out = around.pushOut(at.position);
            if (around.ground(out) && !cutBy(out)) {
                at.position = out;
            }
        }
        floor = around.ground(at.position);
    }
    // Over none before the step nor after it, the party is put back where it
    // last had one (read from the exe, 0x463b3a-0x463b69).
    if (!floor && body.lastOverFloor) {
        at.position = *body.lastOverFloor;
        body.verticalSpeed = 0.0f;
        body.highest = at.position.z;
        return 0.0f;
    }
    const float moved = std::hypot(at.position.x - from.x, at.position.y - from.y);
    body.aboveFloor = floor ? from.z - floor->height : std::numeric_limits<float>::max();

    // In flight there is no gravity: the party keeps its height but as it is
    // flown up or down, no higher than the ceiling of flight (the exe's), and
    // lands on the ground it meets, unhurt.
    if (body.flying) {
        body.verticalSpeed = 0.0f;
        float z = from.z + (flightRise * seconds);
        if (z > from.z) {
            z = std::min(z, std::max(from.z, movement.flyCeiling));
            if (around.ceiling) {
                if (const auto ceiling = around.ceiling(from); ceiling && z + movement.height > *ceiling) {
                    z = std::max(from.z, *ceiling - movement.height); // the head meets it
                }
            }
        }
        at.position.z = z;
        if (floor && at.position.z <= floor->height) {
            at.position.z = floor->height;
            body.flying = false;
            body.onGround = true;
            body.softLanding = false;
        }
        body.highest = at.position.z;
        return 0.0f;
    }

    if (body.onGround) {
        if (jumped && !sliding) { // no jump from a steep slope (the exe's)
            body.onGround = false;
            body.verticalSpeed = movement.jumpSpeed;
        } else if (!floor) {
            return 0.0f;
        } else if (movement.followsSlopesDown &&
                   from.z + (body.verticalSpeed * seconds) - floor->height > moved) {
            // The ground drops away faster than a 45-degree slope below where
            // the party goes (sliding, along the slope): a ledge.
            body.onGround = false;
            body.verticalSpeed = 0.0f;
        } else if (!movement.followsSlopesDown) {
            // The exe's: sinking below where it stood, the party ends a unit
            // above that, its vertical speed spent; more than a unit above
            // the ground there, it is in the air (so each step down a slope
            // is a fall from rest), else it stands on the ground.
            float z = from.z + (body.verticalSpeed * seconds);
            if (z < from.z) {
                z = from.z + 1.0f;
                body.verticalSpeed = 0.0f;
            }
            if (z > floor->height + 1.0f) {
                body.onGround = false;
                at.position.z = z;
                return 0.0f;
            }
            body.verticalSpeed = 0.0f;
            at.position.z = floor->height;
            return 0.0f;
        } else {
            // No higher than a unit above the ground where its vertical speed
            // would have taken it, the party stands on it and stops rising or
            // sinking (the exe's: in the air only above that).
            if (from.z + (body.verticalSpeed * seconds) <= floor->height + 1.0f) {
                body.verticalSpeed = 0.0f;
            }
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
    body.highest = std::max(body.highest, at.position.z);
    if (floor && at.position.z <= floor->height) {
        at.position.z = floor->height;
        body.verticalSpeed = 0.0f;
        body.onGround = true;
        const float fell = body.highest - floor->height;
        body.highest = floor->height;
        return std::exchange(body.softLanding, false) ? 0.0f : std::max(fell, 0.0f);
    }
    return 0.0f;
}

namespace {

// The terrain under (x, y): its height, its gradient (rise per unit east
// and north) and how far its corners differ, on the triangle the point is in.
struct TerrainPoint {
    float height = 0.0f;
    Vec2 gradient{0.0f};
    float rise = 0.0f;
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
                .gradient = Vec2(northEast - northWest, northEast - southEast) / kCellSize,
                .rise = std::max({northWest, northEast, southEast}) -
                        std::min({northWest, northEast, southEast})};
    }
    return {.height = northWest + (v * (southWest - northWest)) + (u * (southEast - southWest)),
            .gradient = Vec2(southEast - southWest, northWest - southWest) / kCellSize,
            .rise =
                std::max({northWest, southWest, southEast}) - std::min({northWest, southWest, southEast})};
}

} // namespace

float terrainHeight(const data::OdmMap& map, Vec3 position) {
    return terrainAt(map, position).height;
}

bool onTerrain(const data::OdmMap& map, Vec3 position) {
    constexpr float kOnTerrain = 16.0f;
    return position.z <= terrainHeight(map, position) + kOnTerrain;
}

std::optional<float> rayTerrain(const data::OdmMap& map, Vec3 eye, Vec3 direction, float distance) {
    if (map.heights.empty()) {
        return std::nullopt;
    }
    // Steps of a quarter of a cell, then halving the step that went under:
    // no farther than across the map twice.
    constexpr float kStep = 128.0f;
    constexpr float kFarthest = 2.0f * static_cast<float>(data::kOdmCells * data::kOdmCellSize);
    constexpr int kHalvings = 8;
    const auto above = [&](float along) {
        const Vec3 at = eye + (direction * along);
        return at.z > terrainHeight(map, at);
    };
    if (!above(0.0f)) {
        return std::nullopt;
    }
    const float limit = std::min(distance, kFarthest);
    for (float near = 0.0f; near < limit; near += kStep) {
        float far = std::min(near + kStep, limit);
        if (above(far)) {
            continue;
        }
        float low = near;
        for (int i = 0; i < kHalvings; ++i) {
            const float middle = (low + far) / 2.0f;
            (above(middle) ? low : far) = middle;
        }
        return far;
    }
    return std::nullopt;
}

bool terrainSteep(const data::OdmMap& map, Vec3 position, float rise) {
    return terrainAt(map, position).rise > rise;
}

Vec3 terrainNormal(const data::OdmMap& map, Vec3 position) {
    const Vec2 gradient = terrainAt(map, position).gradient;
    return glm::normalize(Vec3(-gradient.x, -gradient.y, 1.0f));
}

Surroundings outdoorSurroundings(const data::OdmMap& map, const data::TileTable& tiles,
                                 const Collider& collider, const rules::Movement& movement) {
    return {
        .ground = [&map, &tiles, &collider, &movement](Vec3 feet) -> std::optional<Ground> {
            Ground ground{.height = terrainHeight(map, feet),
                          .steep = terrainSteep(map, feet, movement.steepRise),
                          .water = overWater(map, tiles, feet),
                          .normal = terrainNormal(map, feet)};
            if (const auto floor = collider.floorUnder(feet, feet.z + movement.stepHeight);
                floor && *floor >= ground.height) {
                ground = {.height = *floor, .steep = false, .water = false, .normal = Vec3(0.0f, 0.0f, 1.0f)};
            }
            return ground;
        },
        .pushOut =
            [&collider, &movement](Vec3 feet) {
                return collider.pushOut(feet, movement.radius, movement.height, movement.stepHeight);
            },
        .ceiling = [&collider](Vec3 feet) { return collider.ceilingAbove(feet, feet.z); },
        .blocked =
            [&collider, &movement](Vec3 from, Vec3 to) {
                return collider.walksInto(from, to, movement.radius, movement.height, movement.stepHeight);
            }};
}

Surroundings indoorSurroundings(const Collider& collider, const rules::Movement& movement) {
    return {.ground = [&collider, &movement](Vec3 feet) -> std::optional<Ground> {
                // A steep face of a sector's floor list the party slides down
                // (read from the exe, FUN_00463a20).
                if (const auto floor = collider.groundUnder(feet, feet.z + movement.stepHeight)) {
                    return Ground{.height = floor->height + movement.indoorLift,
                                  .steep = floor->steep,
                                  .water = false,
                                  .normal = floor->normal};
                }
                return std::nullopt;
            },
            .pushOut =
                [&collider, &movement](Vec3 feet) {
                    // A wall meets the exe's upper ball only as high as its middle.
                    return collider.pushOut(feet, movement.radius, movement.height - movement.ceilingGive,
                                            movement.stepHeight);
                },
            .ceiling = [&collider](Vec3 feet) { return collider.ceilingAbove(feet, feet.z); },
            .blocked =
                [&collider, &movement](Vec3 from, Vec3 to) {
                    return collider.walksInto(from, to, movement.radius, movement.height,
                                              movement.stepHeight);
                }};
}

Surroundings surroundingsOf(const World& world, const rules::Movement& movement) {
    if (const data::OutdoorMapFiles* map = world.outdoor()) {
        return outdoorSurroundings(map->geometry, world.tiles(), world.collider(), movement);
    }
    if (world.indoor() != nullptr) {
        return indoorSurroundings(world.collider(), movement);
    }
    return {
        .ground = [](Vec3) { return std::optional<Ground>(); }, .pushOut = {}, .ceiling = {}, .blocked = {}};
}

} // namespace mm6r::game
