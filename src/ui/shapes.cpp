#include "mm6r/ui/shapes.h"

#include <cmath>
#include <numbers>

namespace mm6r::ui {

namespace {

// Each pixel is sampled at 4 x 4 points for the share a shape covers.
constexpr int kSamples = 4;
constexpr float kOpaque = 255.0f;

// The share of pixel (x, y) where `inside(px, py)` holds, px and py in
// pixels from the top left.
template <typename Inside>
float coverage(u32 x, u32 y, const Inside& inside) {
    int hits = 0;
    for (int sy = 0; sy < kSamples; ++sy) {
        for (int sx = 0; sx < kSamples; ++sx) {
            const float px = static_cast<float>(x) + ((static_cast<float>(sx) + 0.5f) / kSamples);
            const float py = static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSamples);
            hits += inside(px, py) ? 1 : 0;
        }
    }
    return static_cast<float>(hits) / (kSamples * kSamples);
}

// Whether (px, py) is inside the oval of centre (cx, cy) and radii a, b.
bool inOval(float px, float py, float cx, float cy, float a, float b) {
    if (a <= 0.0f || b <= 0.0f) {
        return false;
    }
    const float dx = (px - cx) / a;
    const float dy = (py - cy) / b;
    return (dx * dx) + (dy * dy) <= 1.0f;
}

} // namespace

void maskOval(core::Image& image) {
    const float cx = static_cast<float>(image.width()) / 2.0f;
    const float cy = static_cast<float>(image.height()) / 2.0f;
    for (u32 y = 0; y < image.height(); ++y) {
        for (u32 x = 0; x < image.width(); ++x) {
            const float share =
                coverage(x, y, [&](float px, float py) { return inOval(px, py, cx, cy, cx, cy); });
            auto& pixel = image.at(x, y);
            pixel.a = static_cast<u8>(std::lround(static_cast<float>(pixel.a) * share));
        }
    }
}

core::Image ovalArc(u32 width, u32 height, float thickness, ArcSide side, float span) {
    core::Image image(width, height);
    const float a = static_cast<float>(width) / 2.0f;
    const float b = static_cast<float>(height) / 2.0f;
    const float limit = std::sin(span * std::numbers::pi_v<float> / 180.0f);
    const auto inside = [&](float px, float py) {
        if ((side == ArcSide::Left) != (px < a)) {
            return false;
        }
        if (!inOval(px, py, a, b, a, b) || inOval(px, py, a, b, a - thickness, b - thickness)) {
            return false;
        }
        // The oval's parameter: sin of it is the height from the middle over b.
        return std::abs(py - b) / b <= limit;
    };
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            const float share = coverage(x, y, inside);
            image.at(x,
                     y) = {.r = 255, .g = 255, .b = 255, .a = static_cast<u8>(std::lround(kOpaque * share))};
        }
    }
    return image;
}

std::pair<float, float> arcRows(float span) noexcept {
    const float half = std::sin(span * std::numbers::pi_v<float> / 180.0f) / 2.0f;
    return {0.5f - half, 0.5f + half};
}

} // namespace mm6r::ui
