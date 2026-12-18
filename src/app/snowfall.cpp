#include "mm6r/app/snowfall.h"

#include <algorithm>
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

// How far `p` is from the segment from `a` to `b`.
float fromSegment(Vec2 p, Vec2 a, Vec2 b) {
    const Vec2 ab = b - a;
    const float along =
        std::clamp(((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / ((ab.x * ab.x) + (ab.y * ab.y)), 0.0f, 1.0f);
    const Vec2 d = p - (a + (ab * along));
    return std::sqrt((d.x * d.x) + (d.y * d.y));
}

} // namespace

core::Image snowflakePicture(int side, bool crystal) {
    core::Image image(static_cast<u32>(std::max(side, 0)), static_cast<u32>(std::max(side, 0)));
    if (side <= 0) {
        return image;
    }
    const float half = static_cast<float>(side) / 2.0f;
    // The lines of the crystal, in parts of the half side from the middle.
    struct Line {
        Vec2 from;
        Vec2 to;
    };
    std::vector<Line> lines;
    if (crystal) {
        constexpr int kArms = 6;
        constexpr float kArm = 0.92f;
        constexpr std::array<std::array<float, 2>, 2> kBranches{
            {{0.45f, 0.34f}, {0.7f, 0.22f}}}; // where, how long
        constexpr float kBranchTurn = std::numbers::pi_v<float> / 3.0f;
        for (int arm = 0; arm < kArms; ++arm) {
            const float angle = (std::numbers::pi_v<float> / 2.0f) + (static_cast<float>(arm) * kBranchTurn);
            const Vec2 out(std::cos(angle), std::sin(angle));
            lines.push_back({Vec2(0.0f), out * kArm});
            for (const auto& [where, length] : kBranches) {
                const Vec2 at = out * (kArm * where);
                for (const float turn : {kBranchTurn, -kBranchTurn}) {
                    const Vec2 way(std::cos(angle + turn), std::sin(angle + turn));
                    lines.push_back({at, at + (way * length)});
                }
            }
        }
    }
    const float width = 1.4f / half; // a line's half width, in parts of the half side
    const float soft = 1.0f / half;  // its smoothed edge
    for (int y = 0; y < side; ++y) {
        for (int x = 0; x < side; ++x) {
            const Vec2 p((static_cast<float>(x) + 0.5f - half) / half,
                         (static_cast<float>(y) + 0.5f - half) / half);
            float alpha = 0.0f;
            if (crystal) {
                float nearest = 1.0e9f;
                for (const auto& line : lines) {
                    nearest = std::min(nearest, fromSegment(p, line.from, line.to));
                }
                alpha = std::clamp(1.0f - ((nearest - width) / soft), 0.0f, 1.0f);
                // A little glow round the middle.
                const float r2 = (p.x * p.x) + (p.y * p.y);
                alpha = std::max(alpha, 0.8f * std::exp(-r2 * 30.0f));
            } else {
                const float r2 = (p.x * p.x) + (p.y * p.y);
                alpha = std::exp(-r2 * 4.5f);
                alpha = r2 >= 1.0f ? 0.0f : alpha;
            }
            constexpr float kFull = 255.0f;
            image.at(static_cast<u32>(x), static_cast<u32>(y)) = {
                .r = 255, .g = 255, .b = 255, .a = static_cast<u8>(std::lround(alpha * kFull))};
        }
    }
    return image;
}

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
