#include "mm6r/app/snowfall.h"

#include <array>
#include <cmath>
#include <numbers>
#include <random>

namespace mm6r::app {

namespace {

struct Flakes {
    int count;
    float size;  // pixels of the exe's view, 344 high
    float fall;  // pixels a second
    float sway;  // pixels either way
    float drift; // pixels a second to the right
};
constexpr float kViewHeight = 344.0f;
constexpr std::array kKinds{Flakes{.count = 700, .size = 1.0f, .fall = 45.0f, .sway = 3.0f, .drift = 30.0f},
                            Flakes{.count = 250, .size = 2.0f, .fall = 120.0f, .sway = 6.0f, .drift = -20.0f},
                            Flakes{.count = 50, .size = 4.0f, .fall = 240.0f, .sway = 10.0f, .drift = 0.0f}};

// `value` within `span`, over again.
float within(double value, double span) {
    return static_cast<float>(value - (std::floor(value / span) * span));
}

} // namespace

std::vector<render::Canvas::Quad> snowflakes(double seconds, float yaw, float pitch, float fieldOfView,
                                             Vec2 size) {
    std::vector<render::Canvas::Quad> out;
    if (size.x <= 0.0f || size.y <= 0.0f || fieldOfView <= 0.0f) {
        return out;
    }
    const float scale = size.y / kViewHeight;
    // The view turned by its field moves them by its height; they are placed
    // over a whole number of views a turn, so a full turn brings them back.
    const double turn = 2.0 * std::numbers::pi;
    const double around = turn / fieldOfView * static_cast<double>(size.y);
    const double wide = around / std::max(1.0, std::floor(around / static_cast<double>(size.x)));
    const double along = static_cast<double>(yaw) / turn * around;
    const double up = static_cast<double>(pitch) / fieldOfView * static_cast<double>(size.y);
    std::minstd_rand random(1); // the same flakes every frame
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    for (const auto& kind : kKinds) {
        const double high = static_cast<double>(size.y) + (kind.size * scale);
        for (int i = 0; i < kind.count; ++i) {
            const double x = unit(random);
            const double y = unit(random);
            const double phase = unit(random) * turn;
            const double pace = 0.75 + (0.5 * unit(random));
            const double sway = std::sin(phase + (seconds * pace * 2.0)) * kind.sway * scale;
            const Vec2 at(within((x * wide) + (seconds * kind.drift * scale) + sway + along, wide),
                          within((y * high) + (seconds * pace * kind.fall * scale) + up, high) -
                              (kind.size * scale));
            if (at.x < size.x) {
                out.push_back({.position = at, .size = Vec2(kind.size * scale)});
            }
        }
    }
    return out;
}

} // namespace mm6r::app
