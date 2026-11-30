#include "mm6r/ui/scroll_bar.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace mm6r::ui {

std::size_t ScrollBar::moved(std::size_t first, int by) const noexcept {
    const auto to = static_cast<std::int64_t>(std::min(first, last())) + by;
    return static_cast<std::size_t>(std::clamp<std::int64_t>(to, 0, static_cast<std::int64_t>(last())));
}

float ScrollBar::thumbTop(std::size_t first) const noexcept {
    if (!needed()) {
        return 0.0f;
    }
    return (length - thumb) * static_cast<float>(std::min(first, last())) / static_cast<float>(last());
}

std::size_t ScrollBar::firstAt(float top) const noexcept {
    const float room = length - thumb;
    if (!needed() || room <= 0.0f) {
        return 0;
    }
    const float share = std::clamp(top / room, 0.0f, 1.0f);
    return static_cast<std::size_t>(std::lround(share * static_cast<float>(last())));
}

} // namespace mm6r::ui
