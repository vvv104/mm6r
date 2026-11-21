#include "mm6r/game/party_motion.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace mm6r::game {

float stepParty(PartyBody& body, const MotionInput& input, const rules::Movement& movement, float seconds,
                const GroundHeight& ground) {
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
    at.position.x += step.x;
    at.position.y += step.y;

    const std::optional<float> floor = ground(at.position);
    if (body.onGround) {
        if (input.jump) {
            body.onGround = false;
            body.verticalSpeed = movement.jumpSpeed;
        } else if (!floor) {
            return 0.0f;
        } else if (at.position.z - *floor > std::hypot(step.x, step.y)) {
            // The ground drops away faster than a 45-degree slope: a ledge.
            body.onGround = false;
            body.verticalSpeed = 0.0f;
        } else {
            at.position.z = *floor;
            return 0.0f;
        }
    }

    body.verticalSpeed -= movement.gravity * seconds;
    at.position.z += body.verticalSpeed * seconds;
    if (floor && at.position.z <= *floor) {
        const float landed = -body.verticalSpeed;
        at.position.z = *floor;
        body.verticalSpeed = 0.0f;
        body.onGround = true;
        return landed;
    }
    return 0.0f;
}

float terrainHeight(const data::OdmMap& map, Vec3 position) {
    constexpr auto kCells = static_cast<float>(data::kOdmCells);
    constexpr auto kCellSize = static_cast<float>(data::kOdmCellSize);
    if (map.heights.size() < data::kOdmCells * data::kOdmCells) {
        return 0.0f;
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
        return northWest + (u * (northEast - northWest)) + (v * (southEast - northEast));
    }
    return northWest + (v * (southWest - northWest)) + (u * (southEast - southWest));
}

} // namespace mm6r::game
