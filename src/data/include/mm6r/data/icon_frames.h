#pragma once

#include "mm6r/core/result.h"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// One frame of the animated icon table (dift.bin in icons.lod): the
// glimmer over the panel's food and gold, the frames of the selected
// character and the like.
//
// Record, 32 bytes:
//   +0   char[12] group name (set on the first frame of a group only)
//   +12  char[12] icon name (icons.lod)
//   +24  i16 frame time
//   +26  i16 total time of the group (first frame only)
//   +28  u16 flags
//   +30  i16 icon id (filled by the game at run time; 0 in the file)
//
// A group is a run of frames that starts with a kFirst frame and goes on
// while kHasMore is set.
//
// Source: observed on the MM6 dift.bin (03-data-formats.md).
struct IconFrame {
    static constexpr std::uint16_t kHasMore = 0x0001; // the group continues with the next frame
    static constexpr std::uint16_t kFirst = 0x0004;   // first frame of a group

    std::string group;
    std::string icon;
    std::int16_t time = 0;
    std::int16_t totalTime = 0;
    std::uint16_t flags = 0;
};

// The animated icon table. Layout: u32 frame count, frame records.
class IconFrameTable {
public:
    static core::Result<IconFrameTable> parse(std::span<const std::byte> bytes);

    [[nodiscard]] std::span<const IconFrame> frames() const noexcept { return m_frames; }

    // The frames of the group named `name` (ignoring case); none if no
    // group has that name.
    [[nodiscard]] std::span<const IconFrame> group(std::string_view name) const;

private:
    std::vector<IconFrame> m_frames;
};

} // namespace mm6r::data
