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

namespace {

// The first of `targets` an object of `height` and `radius` at `at` meets.
std::optional<std::size_t> metTarget(Vec3 at, float height, float radius, std::span<const Target> targets) {
    for (std::size_t t = 0; t < targets.size(); ++t) {
        const auto& target = targets[t];
        const Vec2 off(at.x - target.base.x, at.y - target.base.y);
        if (glm::length(off) <= target.radius + radius && at.z + height >= target.base.z &&
            at.z <= target.base.z + target.height) {
            return t;
        }
    }
    return std::nullopt;
}

} // namespace

MissileStep flyMissile(FlyingObject& object, const ObjectSurroundings& around, float height, float radius,
                       float seconds, std::span<const Target> targets, float gravity) {
    const float step = std::max(1.0f, radius / 2.0f);
    const int steps = std::max(1, static_cast<int>(std::ceil(glm::length(object.velocity) * seconds / step)));
    const float part = seconds / static_cast<float>(steps);
    for (int i = 0; i < steps; ++i) {
        object.velocity.z -= gravity * part;
        object.position += object.velocity * part;
        const Vec3 at = object.position;
        if (const auto met = metTarget(at, height, radius, targets)) {
            return {.state = MissileState::StruckTarget, .target = *met};
        }
        if (around.pushOut && glm::length(Vec2(around.pushOut(at)) - Vec2(at)) > 0.0f) {
            return {.state = MissileState::Struck};
        }
        const auto floor = around.ground ? around.ground(at) : std::nullopt;
        if (!floor || at.z < floor->height) {
            return {.state = floor && floor->water ? MissileState::Sunk : MissileState::Struck};
        }
        if (const auto ceiling = around.ceiling ? around.ceiling(at) : std::nullopt;
            ceiling && at.z + height > *ceiling) {
            return {.state = MissileState::Struck};
        }
    }
    return {};
}

ObjectState stepObject(FlyingObject& object, const ObjectSurroundings& around, float height, float radius,
                       float seconds, const rules::ObjectRules& rules, std::span<const Target> targets,
                       std::size_t* struck) {
    auto& velocity = object.velocity;
    auto& position = object.position;
    object.met = 0;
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
        if (const auto met = metTarget(position, height, radius, targets)) {
            if (struck != nullptr) {
                *struck = *met;
            }
            return ObjectState::StruckTarget;
        }
        if (around.pushOut) {
            const Vec3 out = around.pushOut(position);
            const Vec2 push(out.x - position.x, out.y - position.y);
            if (glm::length(push) > 0.0f) {
                position = out;
                turnOff(velocity, Vec3(glm::normalize(push), 0.0f), rules);
                velocity *= rules.strikeKeeps();
                ++object.met;
            }
        }
        if (const auto ceiling = around.ceiling ? around.ceiling(position) : std::nullopt;
            ceiling && position.z + height > *ceiling) {
            position.z = *ceiling - height;
            turnOff(velocity, Vec3(0.0f, 0.0f, -1.0f), rules);
            velocity *= rules.strikeKeeps();
            ++object.met;
        }
        const auto floor = around.ground ? around.ground(position) : std::nullopt;
        if (!floor || position.z >= floor->height) {
            continue;
        }
        if (floor->water) {
            return ObjectState::Sunk;
        }
        position.z = floor->height + kAbove;
        ++object.met;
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
