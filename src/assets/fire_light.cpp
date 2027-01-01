#include "mm6r/assets/fire_light.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mm6r::assets {

namespace {

// A value 0..1 for each whole step of `x`, the same for the same step.
float stepValue(std::int64_t step) {
    auto h = static_cast<std::uint32_t>(step) * 0x9E3779B1U;
    h ^= h >> 15U;
    h *= 0x85EBCA77U;
    h ^= h >> 13U;
    return static_cast<float>(h & 0xFFFFU) / 65535.0f;
}

// Value noise 0..1 along `x`, eased between its steps.
float smoothNoise(double x) {
    const double floor = std::floor(x);
    const auto step = static_cast<std::int64_t>(floor);
    const auto t = static_cast<float>(x - floor);
    const float eased = t * t * (3.0f - (2.0f * t));
    return stepValue(step) + ((stepValue(step + 1) - stepValue(step)) * eased);
}

} // namespace

float fireFlicker(double seconds, float seed) {
    // Two layers: a slow swell and a quicker flutter, apart in their steps.
    constexpr double kSlow = 3.1; // steps a second
    constexpr double kQuick = 8.3;
    constexpr float kSlowShare = 0.65f;
    const float slow = smoothNoise((seconds * kSlow) + (seed * 17.13));
    const float quick = smoothNoise((seconds * kQuick) + (seed * 5.71) + 1000.0);
    const float n = (kSlowShare * slow) + ((1.0f - kSlowShare) * quick);
    return kFlickerLow + ((kFlickerHigh - kFlickerLow) * n);
}

Vec3 fireLightAt(Vec3 point, Vec3 normal, std::span<const FireLight> lights) {
    constexpr float kSprite = 0.5f;
    const float length = glm::length(normal);
    Vec3 sum(0.0f);
    for (const auto& light : lights) {
        const Vec3 towards = light.position - point;
        const float distance = glm::length(towards);
        if (light.radius <= 0.0f || distance >= light.radius) {
            continue;
        }
        const float fall = 1.0f - (distance / light.radius);
        float facing = kSprite;
        if (length > 0.0f) {
            facing = distance > 0.0f ? std::max(glm::dot(normal / length, towards / distance), 0.0f) : 1.0f;
        }
        sum += light.colour * (fall * fall * facing);
    }
    return sum;
}

std::vector<FireLight> nearestFireLights(std::span<const FireLight> lights, const std::vector<bool>& sectors,
                                         Vec3 eye, std::size_t count) {
    std::vector<FireLight> out;
    for (const auto& light : lights) {
        if (light.sector == 0 || sectors.empty() ||
            (light.sector < sectors.size() && sectors[light.sector])) {
            out.push_back(light);
        }
    }
    const auto away = [&](const FireLight& light) { return glm::length(light.position - eye); };
    std::ranges::stable_sort(out, {}, away);
    if (out.size() > count) {
        const float next = away(out[count]);
        out.resize(count);
        if (next > 0.0f) {
            for (auto& light : out) {
                light.colour *= std::clamp((next - away(light)) / (kFireFade * next), 0.0f, 1.0f);
            }
        }
    }
    return out;
}

bool burnsAsPlasma(std::span<const ObjectLight> lights, std::uint16_t object) {
    if (object == 0) {
        return false;
    }
    return std::ranges::any_of(lights, [object](const ObjectLight& kind) {
        const bool ours = kind.object == object || kind.object == object + 1;
        return ours && (kind.ball || kind.burstOf || kind.engulf);
    });
}

float burstRadius(float radius, float grow, float age) {
    // Eased out: the swelling slows as the cube of the life left.
    const float t = std::clamp(age, 0.0f, 1.0f);
    const float rest = 1.0f - t;
    return radius * (1.0f + ((grow - 1.0f) * (1.0f - (rest * rest * rest))));
}

FireLight objectFireLight(const ObjectLight& kind, Vec3 position, std::optional<float> left, float flicker) {
    const float life = std::clamp(left.value_or(1.0f), 0.0f, 1.0f);
    if (kind.engulf) {
        // As its fire (shaders/plasma): growing as it climbs within its
        // first sixth, whole, then dying down from half its life.
        const auto smooth = [](float from, float to, float x) {
            const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
            return t * t * (3.0f - (2.0f * t));
        };
        const float age = 1.0f - life;
        return {.position = position,
                .radius = kind.light,
                .colour = kFireColour * (kind.strength * smooth(0.0f, 0.17f, age) *
                                         (1.0f - smooth(0.5f, 1.0f, age)) * flicker)};
    }
    const float reach = left ? 0.5f + (0.5f * life) : 1.0f;
    return {.position = position,
            .radius = kind.light * reach,
            .colour = kFireColour * (kind.strength * life * flicker)};
}

bool lightInView(const FireLight& light, Vec3 eye, Vec3 forward, Vec3 right, Vec3 up, float wide,
                 float high) {
    const Vec3 d = light.position - eye;
    const float ahead = glm::dot(d, forward);
    if (ahead < -light.radius) {
        return false;
    }
    // Each side a plane through the eye: how far the light stands out of it.
    const auto inside = [&](float across, float slope) {
        const float length = std::sqrt(1.0f + (slope * slope));
        return (std::abs(across) - (slope * ahead)) / length <= light.radius;
    };
    return inside(glm::dot(d, right), wide) && inside(glm::dot(d, up), high);
}

} // namespace mm6r::assets
