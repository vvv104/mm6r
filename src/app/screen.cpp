#include "mm6r/app/screen.h"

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

} // namespace mm6r::app
