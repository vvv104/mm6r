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

std::optional<std::size_t> chooseAim(std::span<const AimSight> seen, std::optional<std::size_t> held,
                                     float cone, float hold, float margin) {
    // The nearest the aim may go to: in the cone, or the one held.
    float nearest = std::numeric_limits<float>::infinity();
    for (const auto& sight : seen) {
        if (sight.gap <= cone || sight.index == held) {
            nearest = std::min(nearest, sight.gap);
        }
    }
    if (held) {
        const auto kept = std::ranges::find(seen, *held, &AimSight::index);
        if (kept != seen.end() && kept->gap <= hold && kept->gap <= nearest + margin) {
            return held;
        }
    }
    const AimSight* best = nullptr;
    for (const auto& sight : seen) {
        if (sight.gap > cone || sight.gap > nearest + margin) {
            continue;
        }
        if (best == nullptr || sight.health < best->health ||
            (sight.health == best->health && sight.gap < best->gap)) {
            best = &sight;
        }
    }
    return best != nullptr ? std::optional(best->index) : std::nullopt;
}

} // namespace mm6r::game
