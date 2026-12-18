#include "mm6r/assets/outdoor_lighting.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

namespace mm6r::assets {

namespace {

constexpr float kNightStart = 21.0f;
constexpr float kNightEnd = 5.0f;
constexpr float kSunsetDarkness = 20.0f;
constexpr float kNightDarkness = 28.0f;

float wrapHour(float hour) {
    const float h = std::fmod(hour, 24.0f);
    return h < 0.0f ? h + 24.0f : h;
}

bool isNight(float h) {
    return h >= kNightStart || h < kNightEnd;
}

// (hour, brightness) points of the sky, linearly between them; two points at
// one hour make a step, the later one holding from that hour on.
struct Point {
    float hour;
    float value;
};
constexpr std::array<Point, 11> kSky{{
    {.hour = 0.0f, .value = 0.1f},
    {.hour = 5.0f, .value = 0.1f},
    {.hour = 5.0f, .value = 0.43f},
    {.hour = 5.25f, .value = 0.46f},
    {.hour = 5.45f, .value = 0.84f},
    {.hour = 5.67f, .value = 1.0f},
    {.hour = 20.0f, .value = 1.0f},
    {.hour = 20.8f, .value = 0.37f},
    {.hour = 21.0f, .value = 0.37f},
    {.hour = 21.0f, .value = 0.1f},
    {.hour = 24.0f, .value = 0.1f},
}};

} // namespace

float outdoorDarkness(float hour) {
    const float h = wrapHour(hour);
    if (isNight(h)) {
        return kNightDarkness;
    }
    const float sun = std::sin(std::numbers::pi_v<float> * (h - kNightEnd) / (kNightStart - kNightEnd));
    return std::max(0.0f, kSunsetDarkness * (1.0f - sun));
}

float outdoorSkyBrightness(float hour) {
    const float h = wrapHour(hour);
    for (std::size_t i = 1; i < kSky.size(); ++i) {
        if (h < kSky[i].hour) {
            const auto& a = kSky[i - 1];
            const auto& b = kSky[i];
            const float t = (h - a.hour) / (b.hour - a.hour);
            return a.value + ((b.value - a.value) * t);
        }
    }
    return kSky.back().value;
}

std::optional<PointLight> partyLight(Vec3 eye, float hour, float reach) {
    if (!isNight(wrapHour(hour))) {
        return std::nullopt;
    }
    return PointLight{
        .position = eye, .radius = kPartyLightRadius * reach, .brightness = kDarknessLevels, .sector = 0};
}

float shadeUniform(float darkness, Vec3 point, std::span<const PointLight> lights) {
    // assets::shade at full darkness depth gives the uniform level.
    return shade(darkness, kFullDarknessDepth, point, lights);
}

float fogShare(Vec2 position, float edge, float depth) {
    const float beyond = std::max(std::abs(position.x), std::abs(position.y)) - edge;
    const float t = std::clamp(beyond / depth, 0.0f, 1.0f);
    return t * t * (3.0f - (2.0f * t));
}

namespace {

float smooth(float from, float to, float x) {
    const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - (2.0f * t));
}

} // namespace

Daylight daylight(Vec3 sun, Vec3 moon, float moonLit, float cover) {
    // Strengths fitted by eye: a face turned to the noon sun under a clear
    // sky somewhat brighter than its texture, one turned away at under a
    // third of it; at night the stars' light lets the land be seen dimly
    // all round, the moon more.
    constexpr float kSun = 1.0f;
    constexpr float kMoon = 0.25f;
    constexpr float kDaySky = 0.42f;
    constexpr float kNightSky = 0.24f;
    const Vec3 white(1.0f, 0.97f, 0.92f);
    const Vec3 red(1.0f, 0.55f, 0.32f);
    const Vec3 moonColour(0.62f, 0.72f, 1.0f);
    const Vec3 starColour(0.72f, 0.78f, 1.0f);
    // The clouds themselves shade the direct light where they stand before
    // it (the world shader); over the whole sky they only haze it a little.
    const float clear = 1.0f - (0.3f * cover);
    const float sunUp = smooth(-0.03f, 0.12f, sun.z);
    const float moonUp = smooth(-0.03f, 0.12f, moon.z);
    // The sky's light fades with the sun's height, well before sunset.
    const float day = smooth(-0.12f, 0.2f, sun.z);
    const Vec3 sunColour = glm::mix(red, white, smooth(0.0f, 0.35f, sun.z));
    const Vec3 sunLight = sunColour * (kSun * sunUp * clear);
    const Vec3 moonLight = moonColour * (kMoon * moonLit * moonUp * clear);
    Daylight out{.on = true};
    const bool bySun = glm::dot(sunLight, Vec3(1.0f)) >= glm::dot(moonLight, Vec3(1.0f));
    out.direction = bySun ? sun : moon;
    out.direct = bySun ? sunLight : moonLight;
    // The sky: brighter where the clouds spread the sun's light, a little
    // warm at sunset, pale blue at night, a little more under the moon.
    const float skyDay = kDaySky * (1.0f + (0.6f * cover)) * day;
    const Vec3 dayTint = glm::mix(sunColour, Vec3(0.95f, 0.97f, 1.0f), 0.6f);
    const Vec3 night = (starColour * kNightSky) + (moonColour * (0.05f * moonLit * moonUp));
    out.ambient = (dayTint * skyDay) + (night * (1.0f - day));
    return out;
}

Daylight fogged(Daylight light, float share) {
    const float fog = std::clamp(share, 0.0f, 1.0f);
    constexpr float kTaken = 0.85f;
    constexpr float kSpread = 0.35f;
    light.direct *= 1.0f - (kTaken * fog);
    light.ambient *= 1.0f + (kSpread * fog);
    return light;
}

Vec3 daylit(const Daylight& light, Vec3 normal) {
    constexpr float kAverage = 0.6f; // a sprite, facing every way
    const float facing = glm::dot(normal, normal) > 1.0e-4f
                             ? std::max(glm::dot(glm::normalize(normal), light.direction), 0.0f)
                             : kAverage;
    return light.ambient + (light.direct * facing);
}

} // namespace mm6r::assets
