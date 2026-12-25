#include "mm6r/game/aim.h"

#include <glm/ext/scalar_constants.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mm6r::game {

float aimGap(const AimRay& ray, Vec3 centre, float halfWidth, float halfHeight) {
    const Vec3 to = centre - ray.eye;
    const float depth = glm::dot(to, ray.forward);
    if (depth <= 0.0f) {
        return glm::pi<float>();
    }
    const float aside = std::max(0.0f, std::abs(glm::dot(to, ray.right)) - halfWidth);
    const float up = std::max(0.0f, std::abs(glm::dot(to, ray.above)) - halfHeight);
    return std::atan(std::hypot(aside, up) / depth);
}

bool aimCovered(Vec3 eye, const AimPicture& picture, std::span<const AimPicture> others) {
    const Vec3 to = picture.centre - eye;
    const float distance = glm::length(to);
    if (distance <= 0.0f) {
        return false;
    }
    const Vec3 forward = to / distance;
    const Vec3 level = glm::cross(forward, Vec3(0.0f, 0.0f, 1.0f));
    const Vec3 right = glm::length(level) > 1e-4f ? glm::normalize(level) : Vec3(0.0f, -1.0f, 0.0f);
    const AimRay ray{.eye = eye, .forward = forward, .right = right, .above = glm::cross(right, forward)};
    return std::ranges::any_of(others, [&](const AimPicture& other) {
        return glm::dot(other.centre - eye, forward) < distance &&
               aimGap(ray, other.centre, other.halfWidth, other.halfHeight) == 0.0f;
    });
}

std::optional<std::size_t> chooseAim(std::span<const AimSight> seen, std::optional<std::size_t> held,
                                     float cone, float hold, float margin) {
    // The nearest the aim may go to: in the cone, or the one held.
    float nearest = std::numeric_limits<float>::infinity();
    for (const auto& sight : seen) {
        if (!sight.covered && (sight.gap <= cone || sight.index == held)) {
            nearest = std::min(nearest, sight.gap);
        }
    }
    if (held) {
        const auto kept = std::ranges::find(seen, *held, &AimSight::index);
        if (kept != seen.end() && !kept->covered && kept->gap <= hold && kept->gap <= nearest + margin) {
            return held;
        }
    }
    const AimSight* best = nullptr;
    for (const auto& sight : seen) {
        if (sight.covered || sight.gap > cone || sight.gap > nearest + margin) {
            continue;
        }
        if (best == nullptr || sight.health < best->health ||
            (sight.health == best->health && sight.gap < best->gap)) {
            best = &sight;
        }
    }
    return best != nullptr ? std::optional(best->index) : std::nullopt;
}

Vec3 leadPoint(Vec3 from, float speed, Vec3 at, Vec3 motion) {
    // |at + motion t - from| = speed t: (v.v - s^2) t^2 + 2 (d.v) t + d.d = 0.
    const Vec3 d = at - from;
    const float a = glm::dot(motion, motion) - (speed * speed);
    const float b = 2.0f * glm::dot(d, motion);
    const float c = glm::dot(d, d);
    if (speed <= 0.0f || glm::dot(motion, motion) <= 0.0f) {
        return at;
    }
    float time = -1.0f;
    if (std::abs(a) < 1e-6f) {
        time = b != 0.0f ? -c / b : -1.0f;
    } else {
        const float root = (b * b) - (4.0f * a * c);
        if (root < 0.0f) {
            return at;
        }
        const float wide = std::sqrt(root);
        const float first = (-b - wide) / (2.0f * a);
        const float second = (-b + wide) / (2.0f * a);
        const float low = std::min(first, second);
        const float high = std::max(first, second);
        time = low > 0.0f ? low : high;
    }
    return time > 0.0f ? at + (motion * time) : at;
}

} // namespace mm6r::game
