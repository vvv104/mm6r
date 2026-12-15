#include "mm6r/assets/indoor_lighting.h"

#include <glm/geometric.hpp>

#include <algorithm>

namespace mm6r::assets {

std::vector<PointLight> indoorLights(const data::BlvMap& map) {
    std::vector<PointLight> lights;
    for (std::size_t s = 0; s < map.sectors.size(); ++s) {
        for (const auto id : map.sectors[s].lights) {
            if (id >= map.lights.size()) {
                continue;
            }
            const auto& light = map.lights[id];
            if ((light.flags & data::BlvLight::kOff) != 0) {
                continue;
            }
            lights.push_back({.position = Vec3(static_cast<float>(light.position[0]),
                                               static_cast<float>(light.position[1]),
                                               static_cast<float>(light.position[2])),
                              .radius = static_cast<float>(light.radius),
                              .brightness = static_cast<float>(light.brightness),
                              .sector = s,
                              .listed = true});
        }
    }
    return lights;
}

float shade(float darkness, float depth, Vec3 point, std::span<const PointLight> lights) {
    float level = darkness * std::clamp(depth / kFullDarknessDepth, 0.0f, 1.0f);
    for (const auto& light : lights) {
        if (light.brightness <= 0.0f || light.radius <= 0.0f) {
            continue;
        }
        const float distance = glm::distance(point, light.position);
        if (distance < light.radius) {
            level =
                std::min(level, kDarknessLevels - (light.brightness * (1.0f - (distance / light.radius))));
        }
    }
    return std::clamp((kDarknessLevels - level) / kDarknessLevels, 0.0f, 1.0f);
}

std::vector<PointLight> nearestLights(std::span<const PointLight> lights, const std::vector<bool>& sectors,
                                      Vec3 eye, std::size_t count) {
    std::vector<PointLight> picked;
    for (const auto& light : lights) {
        if (sectors.empty() || (light.sector < sectors.size() && sectors[light.sector])) {
            picked.push_back(light);
        }
    }
    std::ranges::sort(picked, {},
                      [eye](const PointLight& light) { return glm::distance(light.position, eye); });
    if (picked.size() > count) {
        picked.resize(count);
    }
    return picked;
}

} // namespace mm6r::assets
