#include "mm6r/ui/shapes.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mm6r::ui {

namespace {

// Each pixel is sampled at 4 x 4 points.
constexpr int kSamples = 4;
constexpr float kOpaque = 255.0f;

// Whether (px, py) is inside the oval of centre (cx, cy) and radii a, b.
bool inOval(float px, float py, float cx, float cy, float a, float b) {
    if (a <= 0.0f || b <= 0.0f) {
        return false;
    }
    const float dx = (px - cx) / a;
    const float dy = (py - cy) / b;
    return (dx * dx) + (dy * dy) <= 1.0f;
}

// A point of a tube: whether it is in it, and how far across it lies, 0 at
// one wall to 1 at the other.
struct TubePoint {
    bool inside = false;
    float across = 0.0f;
};

// The tube of a box `width` x `height` at (px, py).
struct Tube {
    float a = 0.0f; // the outer radii
    float b = 0.0f;
    float thickness = 0.0f;
    ArcSide side = ArcSide::Left;
    float span = 0.0f; // radians

    [[nodiscard]] TubePoint at(float px, float py) const {
        const float dx = px - a;
        const float dy = py - b;
        if ((side == ArcSide::Left) != (dx < 0.0f)) {
            return {};
        }
        // The middle line of the tube; the point's parameter on it, across
        // the tube (an end is cut across, not along it).
        const float ma = a - (thickness / 2.0f);
        const float mb = b - (thickness / 2.0f);
        const float parameter = std::atan2(std::abs(dy) / mb, std::abs(dx) / ma);
        if (parameter <= span) {
            // Along the ray from the centre the walls are at 1/ko and 1/ki of the point.
            const float ko = std::hypot(dx / a, dy / b);
            const float ki = std::hypot(dx / (a - thickness), dy / (b - thickness));
            if (ko > 1.0f || ki < 1.0f || ko <= 0.0f) {
                return {};
            }
            const float outer = 1.0f / ko;
            const float inner = 1.0f / ki;
            return {.inside = true, .across = std::clamp((1.0f - inner) / (outer - inner), 0.0f, 1.0f)};
        }
        // A rounded end: a half disc around the end of the middle line.
        const float ex = ma * std::cos(span) * (side == ArcSide::Left ? -1.0f : 1.0f);
        const float ey = mb * std::sin(span) * (dy < 0.0f ? -1.0f : 1.0f);
        const float distance = std::hypot(dx - ex, dy - ey);
        const float radius = thickness / 2.0f;
        if (distance > radius) {
            return {};
        }
        return {.inside = true, .across = 0.5f + (0.5f * distance / radius)};
    }
};

// The colour of a tube's layer `across` it: the liquid lit like a cylinder,
// the glass its two walls and a highlight near the outer one.
core::Rgba8 tubeColour(TubeLayer layer, float across) {
    const float centred = (2.0f * across) - 1.0f;
    if (layer == TubeLayer::Liquid) {
        const float lit = 0.15f + (0.85f * std::pow(std::max(0.0f, 1.0f - (centred * centred)), 0.75f));
        const auto value = static_cast<u8>(std::lround(kOpaque * lit));
        return {.r = value, .g = value, .b = value, .a = 255};
    }
    // The walls: the last tenth on each side; the highlight around 0.72.
    const float wall = std::max(0.0f, (std::abs(centred) - 0.75f) / 0.25f);
    const float highlight = std::max(0.0f, 1.0f - (std::abs(across - 0.72f) / 0.08f));
    const float alpha = std::clamp(0.12f + (0.7f * wall) + (0.6f * highlight), 0.0f, 1.0f);
    const auto grey = static_cast<u8>(std::lround(kOpaque * (0.75f + (0.25f * highlight))));
    return {.r = grey, .g = grey, .b = grey, .a = static_cast<u8>(std::lround(kOpaque * alpha))};
}

} // namespace

void maskOval(core::Image& image) {
    const float cx = static_cast<float>(image.width()) / 2.0f;
    const float cy = static_cast<float>(image.height()) / 2.0f;
    for (u32 y = 0; y < image.height(); ++y) {
        for (u32 x = 0; x < image.width(); ++x) {
            int hits = 0;
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const float px = static_cast<float>(x) + ((static_cast<float>(sx) + 0.5f) / kSamples);
                    const float py = static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSamples);
                    hits += inOval(px, py, cx, cy, cx, cy) ? 1 : 0;
                }
            }
            auto& pixel = image.at(x, y);
            pixel.a = static_cast<u8>(pixel.a * hits / (kSamples * kSamples));
        }
    }
}

core::Image ovalTube(u32 width, u32 height, float thickness, ArcSide side, float span, TubeLayer layer) {
    core::Image image(width, height);
    const Tube tube{.a = static_cast<float>(width) / 2.0f,
                    .b = static_cast<float>(height) / 2.0f,
                    .thickness = thickness,
                    .side = side,
                    .span = span * std::numbers::pi_v<float> / 180.0f};
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            // The colour of the middle sample covered, the alpha by the share covered.
            int hits = 0;
            float across = 0.0f;
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const auto point =
                        tube.at(static_cast<float>(x) + ((static_cast<float>(sx) + 0.5f) / kSamples),
                                static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSamples));
                    if (point.inside) {
                        ++hits;
                        across += point.across;
                    }
                }
            }
            if (hits == 0) {
                continue;
            }
            auto colour = tubeColour(layer, across / static_cast<float>(hits));
            colour.a = static_cast<u8>(colour.a * hits / (kSamples * kSamples));
            image.at(x, y) = colour;
        }
    }
    return image;
}

std::pair<float, float> tubeRows(u32 height, float thickness, float span) noexcept {
    const auto h = static_cast<float>(height);
    if (h <= 0.0f) {
        return {0.0f, 1.0f};
    }
    const float middle = h / 2.0f;
    const float mb = middle - (thickness / 2.0f);
    const float reach = (mb * std::sin(span * std::numbers::pi_v<float> / 180.0f)) + (thickness / 2.0f);
    return {std::max(0.0f, (middle - reach) / h), std::min(1.0f, (middle + reach) / h)};
}

} // namespace mm6r::ui
