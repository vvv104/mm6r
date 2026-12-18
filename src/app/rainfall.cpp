#include "mm6r/app/rainfall.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>

namespace mm6r::app {

namespace {

constexpr float kViewHeight = 344.0f; // the drops' pixels are of a view this high
constexpr int kMostDrops = 900;
constexpr float kWidth = 1.0f;
constexpr float kLength = 9.0f;
constexpr float kFall = 700.0f;  // pixels a second
constexpr float kAside = 220.0f; // pixels a second in a whole wind across

// `value` within `span`, over again.
float within(double value, double span) {
    return static_cast<float>(value - (std::floor(value / span) * span));
}

} // namespace

std::vector<render::Canvas::Quad> raindrops(double seconds, float yaw, float pitch, float fieldOfView,
                                            Vec2 size, float strength, float sideways) {
    std::vector<render::Canvas::Quad> out;
    const int count = static_cast<int>(std::lround(std::clamp(strength, 0.0f, 1.0f) * kMostDrops));
    if (size.x <= 0.0f || size.y <= 0.0f || fieldOfView <= 0.0f || count == 0) {
        return out;
    }
    const float scale = size.y / kViewHeight;
    // As the snow: placed over a whole number of views a turn.
    const double turn = 2.0 * std::numbers::pi;
    const double around = turn / fieldOfView * static_cast<double>(size.y);
    const double wide = around / std::max(1.0, std::floor(around / static_cast<double>(size.x)));
    const double along = static_cast<double>(yaw) / turn * around;
    const double up = static_cast<double>(pitch) / fieldOfView * static_cast<double>(size.y);
    const Vec2 drop(kWidth * scale, kLength * scale);
    const double high = static_cast<double>(size.y) + drop.y;
    const double aside = std::clamp(sideways, -1.0f, 1.0f) * kAside * scale;
    std::minstd_rand random(2); // the same drops every frame
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    out.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        const double x = unit(random);
        const double y = unit(random);
        const double pace = 0.8 + (0.4 * unit(random));
        const Vec2 at(within((x * wide) + (seconds * pace * aside) + along, wide),
                      within((y * high) + (seconds * pace * kFall * scale) + up, high) - drop.y);
        if (at.x < size.x) {
            out.push_back({.position = at, .size = drop});
        }
    }
    return out;
}

float wetness(float wet, float strength, double seconds) {
    const float target = std::clamp(strength, 0.0f, 1.0f);
    // Seconds of the game's run (a game minute is 2): wet in about 10 game
    // minutes, dry in about 70.
    constexpr double kWetting = 12.0;
    constexpr double kDrying = 60.0;
    const double pace = target > wet ? kWetting : kDrying;
    const double kept = std::exp(-std::max(seconds, 0.0) / pace);
    return static_cast<float>(target + ((static_cast<double>(wet) - target) * kept));
}

} // namespace mm6r::app
