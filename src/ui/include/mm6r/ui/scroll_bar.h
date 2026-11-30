#pragma once

#include <cstddef>

namespace mm6r::ui {

// A list shown `shown` at a time with a scroll bar by it: which is shown
// first and where the thumb stands, in any unit.
struct ScrollBar {
    std::size_t count = 0;
    std::size_t shown = 0;
    float length = 0.0f; // of the track
    float thumb = 0.0f;  // of the thumb

    [[nodiscard]] bool needed() const noexcept { return count > shown; }
    // The last that may be shown first.
    [[nodiscard]] std::size_t last() const noexcept { return needed() ? count - shown : 0; }
    // `first` moved by `by`, within the list.
    [[nodiscard]] std::size_t moved(std::size_t first, int by) const noexcept;
    // Where the thumb's top stands on the track.
    [[nodiscard]] float thumbTop(std::size_t first) const noexcept;
    // What is shown first with the thumb's top dragged to `top`.
    [[nodiscard]] std::size_t firstAt(float top) const noexcept;
};

} // namespace mm6r::ui
