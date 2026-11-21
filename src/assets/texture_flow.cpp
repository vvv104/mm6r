#include "mm6r/assets/texture_flow.h"

#include <cmath>
#include <vector>

namespace mm6r::assets {

Vec2 acrossStreaks(const core::Image& image) {
    const Vec2 fallback(1.0f, 0.0f);
    const u32 width = image.width();
    const u32 height = image.height();
    if (width < 2 || height < 2) {
        return fallback;
    }
    std::vector<float> luminance(std::size_t{width} * height);
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            const auto& p = image.at(x, y);
            luminance[(std::size_t{y} * width) + x] = (0.299f * static_cast<float>(p.r)) +
                                                      (0.587f * static_cast<float>(p.g)) +
                                                      (0.114f * static_cast<float>(p.b));
        }
    }
    const auto at = [&](u32 x, u32 y) { return luminance[(std::size_t{y % height} * width) + (x % width)]; };

    // Structure tensor: sums of gx^2, gx gy, gy^2 over the picture.
    double xx = 0.0;
    double xy = 0.0;
    double yy = 0.0;
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            const double gx = at(x + 1, y) - at(x + width - 1, y);
            const double gy = at(x, y + 1) - at(x, y + height - 1);
            xx += gx * gx;
            xy += gx * gy;
            yy += gy * gy;
        }
    }
    const double trace = xx + yy;
    const double spread = std::sqrt(((xx - yy) * (xx - yy)) + (4.0 * xy * xy));
    if (trace <= 0.0 || spread / trace < 0.05) {
        return fallback; // no dominant direction
    }
    // Eigenvector of the larger eigenvalue: the direction brightness changes most.
    const double angle = 0.5 * std::atan2(2.0 * xy, xx - yy);
    Vec2 across(static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle)));
    if (across.x < 0.0f || (across.x == 0.0f && across.y < 0.0f)) {
        across = -across;
    }
    return across;
}

} // namespace mm6r::assets
