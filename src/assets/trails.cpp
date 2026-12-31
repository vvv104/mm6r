#include "mm6r/assets/trails.h"

#include <glm/geometric.hpp>

#include <algorithm>

namespace mm6r::assets {

void leaveTrail(std::vector<TrailMark>& marks, std::span<const TrailMark> now, double seconds, float apart,
                float life) {
    std::erase_if(marks, [seconds, life](const TrailMark& mark) {
        return mark.born > seconds || seconds - mark.born >= static_cast<double>(life);
    });
    constexpr double kFresh = 0.25; // seconds
    for (const auto& thing : now) {
        const bool near = std::ranges::any_of(marks, [&](const TrailMark& mark) {
            return seconds - mark.born < kFresh && glm::length(mark.at - thing.at) < apart;
        });
        if (!near) {
            marks.push_back({.at = thing.at,
                             .born = seconds,
                             .sector = thing.sector,
                             .size = thing.size,
                             .fire = thing.fire});
        }
    }
}

} // namespace mm6r::assets
