#include "mm6r/assets/outdoor_lighting.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace mm6r::assets {

namespace {

// (hour, darkness) points, linearly between them; the day wraps at 24.
struct Point {
    float hour;
    float darkness;
};
constexpr std::array<Point, 8> kDay{{
    {.hour = 0.0f, .darkness = 28.0f},
    {.hour = 5.0f, .darkness = 28.0f},
    {.hour = 6.0f, .darkness = 7.0f},
    {.hour = 7.0f, .darkness = 0.0f},
    {.hour = 19.0f, .darkness = 0.0f},
    {.hour = 20.0f, .darkness = 7.0f},
    {.hour = 21.0f, .darkness = 28.0f},
    {.hour = 24.0f, .darkness = 28.0f},
}};

} // namespace

float outdoorDarkness(float hour) {
    float h = std::fmod(hour, 24.0f);
    if (h < 0.0f) {
        h += 24.0f;
    }
    for (std::size_t i = 1; i < kDay.size(); ++i) {
        if (h <= kDay[i].hour) {
            const auto& a = kDay[i - 1];
            const auto& b = kDay[i];
            const float t = (h - a.hour) / (b.hour - a.hour);
            return a.darkness + ((b.darkness - a.darkness) * t);
        }
    }
    return kDay.back().darkness;
}

std::optional<PointLight> partyLight(Vec3 eye, float hour) {
    if (outdoorDarkness(hour) < kDarknessLevels / 2.0f) {
        return std::nullopt;
    }
    return PointLight{
        .position = eye, .radius = kPartyLightRadius, .brightness = kDarknessLevels, .sector = 0};
}

float shadeUniform(float darkness, Vec3 point, std::span<const PointLight> lights) {
    // assets::shade at full darkness depth gives the uniform level.
    return shade(darkness, kFullDarknessDepth, point, lights);
}

} // namespace mm6r::assets
