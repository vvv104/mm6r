#include "mm6r/app/screen.h"

#include <algorithm>
#include <cmath>

namespace mm6r::app {

GameRect fitAspect(IVec2 window) {
    if (window.x <= 0 || window.y <= 0) {
        return {};
    }
    const float aspect = static_cast<float>(window.x) / static_cast<float>(window.y);
    IVec2 size = window;
    if (aspect > kMaxAspect) {
        size.x = static_cast<int>(std::lround(static_cast<float>(window.y) * kMaxAspect));
    } else if (aspect < kMinAspect) {
        size.y = static_cast<int>(std::lround(static_cast<float>(window.x) / kMinAspect));
    }
    return {.origin = (window - size) / 2, .size = size};
}

float fitScale(Vec2 screen, float width) {
    constexpr float kHeight = 480.0f;
    const float scale = screen.y / kHeight;
    return width > 0.0f ? std::min(scale, screen.x / width) : scale;
}

} // namespace mm6r::app
