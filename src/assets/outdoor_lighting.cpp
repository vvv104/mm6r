#include "mm6r/assets/outdoor_lighting.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace mm6r::assets {

namespace {

// (hour, darkness) points, linearly between them; the day wraps at 24. Two
// points at one hour make a step: the later one holds from that hour on.
struct Point {
    float hour;
    float darkness;
};
constexpr std::array<Point, 9> kDay{{
    {.hour = 0.0f, .darkness = 28.0f},
    {.hour = 5.0f, .darkness = 28.0f},
    {.hour = 5.0f, .darkness = 20.0f},
    {.hour = 6.0f, .darkness = 7.0f},
    {.hour = 7.0f, .darkness = 0.0f},
    {.hour = 19.0f, .darkness = 0.0f},
    {.hour = 20.0f, .darkness = 7.0f},
    {.hour = 21.0f, .darkness = 28.0f},
    {.hour = 24.0f, .darkness = 28.0f},
}};

constexpr float kNightStart = 21.0f;
constexpr float kNightEnd = 5.0f;

float wrapHour(float hour) {
    const float h = std::fmod(hour, 24.0f);
    return h < 0.0f ? h + 24.0f : h;
}

} // namespace

float outdoorDarkness(float hour) {
    const float h = wrapHour(hour);
    for (std::size_t i = 1; i < kDay.size(); ++i) {
        if (h < kDay[i].hour) {
            const auto& a = kDay[i - 1];
            const auto& b = kDay[i];
            const float t = (h - a.hour) / (b.hour - a.hour);
            return a.darkness + ((b.darkness - a.darkness) * t);
        }
    }
    return kDay.back().darkness;
}

std::optional<PointLight> partyLight(Vec3 eye, float hour) {
    const float h = wrapHour(hour);
    if (h < kNightStart && h >= kNightEnd) {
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
