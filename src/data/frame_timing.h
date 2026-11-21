#pragma once

// Internal: looping frame timing shared by the sprite and texture frame tables.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>

namespace mm6r::data::detail {

// Index of the frame shown `time` units after a looping animation started;
// frames with time 0 (or less) are never shown. 0 for an empty run or a run
// without timed frames.
template <typename Frame>
std::size_t loopedFrameAt(std::span<const Frame> frames, std::int64_t time) {
    std::int64_t total = 0;
    for (const auto& frame : frames) {
        total += std::max<std::int64_t>(frame.time, 0);
    }
    if (total == 0) {
        return 0;
    }
    std::int64_t remaining = ((time % total) + total) % total;
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const std::int64_t frameTime = std::max<std::int64_t>(frames[i].time, 0);
        if (remaining < frameTime) {
            return i;
        }
        remaining -= frameTime;
    }
    return 0; // not reached: remaining < total
}

// Case-insensitive ASCII equality of names.
inline bool equalIgnoreCase(std::string_view a, std::string_view b) {
    const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
    return std::ranges::equal(a, b, {}, lower, lower);
}

} // namespace mm6r::data::detail
