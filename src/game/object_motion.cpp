#include "mm6r/game/object_motion.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace mm6r::game {

namespace {

constexpr float kOnGround = 3.0f; // nearer the ground than this it is on it (the exe's)
constexpr float kAbove = 1.0f;    // it lies a unit above the ground (the exe's)

float across(Vec3 velocity) {
    return glm::length(Vec2(velocity));
}

// Down on the ground: it bounces up at half the speed, or stops falling.
void land(FlyingObject& object, const rules::ObjectRules& rules) {
    if (!object.bounces) {
        object.velocity.z = 0.0f;
        return;
    }
    object.velocity.z = -object.velocity.z / 2.0f;
    if (object.velocity.z < rules.leastBounce) {
        object.velocity.z = 0.0f;
    }
}

// Off a surface facing `normal` (unit): back by twice the part of the speed
// into it, at least a part of the whole speed.
void turnOff(Vec3& velocity, Vec3 normal, const rules::ObjectRules& rules) {
    const float into =
        std::max(std::abs(glm::dot(velocity, normal)), glm::length(velocity) / rules.leastTurn);
    velocity += 2.0f * into * normal;
}

// Down a steep slope facing `normal`: the part into it turned along it.
void slide(Vec3& velocity, Vec3 normal) {
    velocity += std::abs(glm::dot(velocity, normal)) * normal;
}

} // namespace

ObjectState stepObject(FlyingObject& object, const ObjectSurroundings& around, float height, float radius,
                       float seconds, const rules::ObjectRules& rules) {
    auto& velocity = object.velocity;
    auto& position = object.position;
    // On the ground it slows, or slides down a steep one; in the air it falls.
    const auto ground = around.ground ? around.ground(position) : std::nullopt;
    if (ground && position.z < ground->height + kOnGround) {
        if (ground->water) {
            return ObjectState::Sunk;
        }
        position.z = ground->height + kAbove;
        if (ground->steep) {
            velocity.z -= rules.gravity * seconds;
            slide(velocity, ground->normal);
        } else {
            land(object, rules);
            velocity *= rules.groundKeeps(seconds);
            if (across(velocity) < rules.restSpeed) {
                velocity = Vec3(0.0f);
                return ObjectState::Resting;
            }
        }
    } else {
        velocity.z -= rules.gravity * seconds;
    }
    // On in steps no longer than half its radius, so that it meets what is
    // in the way.
    const float step = std::max(1.0f, radius / 2.0f);
    const int steps = std::max(1, static_cast<int>(std::ceil(glm::length(velocity) * seconds / step)));
    const float part = seconds / static_cast<float>(steps);
    for (int i = 0; i < steps; ++i) {
        position += velocity * part;
        if (around.pushOut) {
            const Vec3 out = around.pushOut(position);
            const Vec2 push(out.x - position.x, out.y - position.y);
            if (glm::length(push) > 0.0f) {
                position = out;
                turnOff(velocity, Vec3(glm::normalize(push), 0.0f), rules);
                velocity *= rules.strikeKeeps();
            }
        }
        if (const auto ceiling = around.ceiling ? around.ceiling(position) : std::nullopt;
            ceiling && position.z + height > *ceiling) {
            position.z = *ceiling - height;
            turnOff(velocity, Vec3(0.0f, 0.0f, -1.0f), rules);
            velocity *= rules.strikeKeeps();
        }
        const auto floor = around.ground ? around.ground(position) : std::nullopt;
        if (!floor || position.z >= floor->height) {
            continue;
        }
        if (floor->water) {
            return ObjectState::Sunk;
        }
        position.z = floor->height + kAbove;
        if (floor->steep) {
            slide(velocity, floor->normal);
        } else {
            land(object, rules);
            if (!object.bounces && across(velocity) < rules.restSpeed) {
                velocity = Vec3(0.0f);
                return ObjectState::Resting;
            }
        }
        velocity *= rules.strikeKeeps();
    }
    return ObjectState::Moving;
}

} // namespace mm6r::game
