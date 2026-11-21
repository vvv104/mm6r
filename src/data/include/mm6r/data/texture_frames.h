#pragma once

#include "mm6r/core/result.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// One frame of the animated texture table (dtft.bin in icons.lod).
//
// Record, 20 bytes:
//   +0   char[12] texture name (bitmaps.lod)
//   +12  i16 texture id (filled by the game at run time; 0 in the file)
//   +14  i16 frame time
//   +16  i16 total time of the animation (first frame only)
//   +18  u16 flags
//
// An animation is a run of frames that starts with a kFirst frame and goes on
// while kHasMore is set; it is named by the texture of its first frame. A
// face or an event that uses that texture name shows the animation.
//
// Source: observed on the MM6 dtft.bin (03-data-formats.md).
struct TextureFrame {
    static constexpr std::uint16_t kHasMore = 0x0001; // the animation continues with the next frame
    static constexpr std::uint16_t kFirst = 0x0002;   // first frame of an animation

    std::string texture;
    std::int16_t time = 0;
    std::int16_t totalTime = 0;
    std::uint16_t flags = 0;

    [[nodiscard]] bool first() const noexcept { return (flags & kFirst) != 0; }
    [[nodiscard]] bool hasMore() const noexcept { return (flags & kHasMore) != 0; }
};

// Index into `animation` of the frame shown `time` units after a looping
// animation started; frames with time 0 are never shown. Same timing as
// sprite frames (open-questions.md).
[[nodiscard]] std::size_t frameAt(std::span<const TextureFrame> animation, std::int64_t time);

// The animated texture table. Layout: u32 frame count, frame records.
class TextureFrameTable {
public:
    static core::Result<TextureFrameTable> parse(std::span<const std::byte> bytes);

    [[nodiscard]] std::span<const TextureFrame> frames() const noexcept { return m_frames; }

    // Index of the first frame of the animation named `texture` (ignoring
    // case); nullopt if no animation starts with that texture.
    [[nodiscard]] std::optional<std::size_t> findAnimation(std::string_view texture) const;

    // Frames of the animation that starts at `firstFrame`.
    [[nodiscard]] std::span<const TextureFrame> animation(std::size_t firstFrame) const;

private:
    std::vector<TextureFrame> m_frames;
};

} // namespace mm6r::data
