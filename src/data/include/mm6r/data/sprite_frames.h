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

// One frame of the sprite frame table (dsft.bin in icons.lod).
//
// Record, 56 bytes:
//   +0   char[12] group name (set on the first frame of a group only)
//   +12  char[12] sprite name
//   +24  8 x i16 sprite ids (filled by the game at run time; 0 in the file)
//   +40  i32 scale, fixed point 16.16
//   +44  u16 flags (0x20: an object drawn half its picture's height lower,
//        its middle at its point, read from the exe, FUN_00433e40)
//   +46  i16 glow radius
//   +48  i16 palette id (pal<id> in bitmaps.lod; overrides the sprite's own)
//   +50  i16 palette index (run time; 0 in the file)
//   +52  i16 frame time
//   +54  i16 total time of the group (first frame only)
//
// Source: observed on the 6455 frames of the MM6 dsft.bin (03-data-formats.md).
struct SpriteFrame {
    static constexpr std::uint16_t kHasMore = 0x0001;     // the group continues with the next frame
    static constexpr std::uint16_t kLuminous = 0x0002;    // shown at full brightness (with a glow radius)
    static constexpr std::uint16_t kFirst = 0x0004;       // first frame of a group
    static constexpr std::uint16_t kSingleImage = 0x0010; // one image for all directions
    static constexpr std::uint16_t kCentred = 0x0020; // an object's: drawn with its middle at its point (exe)

    std::string group;
    std::string sprite;
    std::int32_t scale = 0; // 16.16
    std::uint16_t flags = 0;
    std::int16_t glowRadius = 0;
    std::int16_t paletteId = 0;
    std::int16_t time = 0;
    std::int16_t totalTime = 0;

    [[nodiscard]] bool first() const noexcept { return (flags & kFirst) != 0; }
    [[nodiscard]] bool hasMore() const noexcept { return (flags & kHasMore) != 0; }
    [[nodiscard]] bool singleImage() const noexcept { return (flags & kSingleImage) != 0; }
    [[nodiscard]] bool luminous() const noexcept { return (flags & kLuminous) != 0; }
    [[nodiscard]] bool centred() const noexcept { return (flags & kCentred) != 0; }

    // Image of a view direction 0..7 (0: front, 4: back). Without
    // kSingleImage, directions 0..4 are the sprites <sprite>0..<sprite>4 and
    // directions 5, 6, 7 reuse images 3, 2, 1, mirrored when flag
    // 1 << (8 + direction) is set.
    struct View {
        std::string sprite;
        bool mirrored = false;
    };
    [[nodiscard]] View view(int direction) const;
};

// Index into `group` of the frame shown `time` units after a looping
// animation started; frames with time 0 are never shown. The group's total
// time equals the sum of its frame times (checked on the MM6 table); the
// unit of time is an open question (open-questions.md). 0 for an empty group
// or a group without timed frames.
[[nodiscard]] std::size_t frameAt(std::span<const SpriteFrame> group, std::int64_t time);

// The sprite frame table: frames in file order, groups as runs of frames
// that start with a kFirst frame.
//
// Layout: u32 frame count, u32 group count, frame records, then one u16 per
// group: the index of its first frame, sorted by group name ignoring case.
class SpriteFrameTable {
public:
    static core::Result<SpriteFrameTable> parse(std::span<const std::byte> bytes);

    [[nodiscard]] std::span<const SpriteFrame> frames() const noexcept { return m_frames; }
    [[nodiscard]] std::size_t groupCount() const noexcept { return m_groupIndex.size(); }

    // Index of the first frame of the group named `name` (ignoring case).
    // Some group names repeat in MM6; the one found first in the sorted index
    // is returned.
    [[nodiscard]] std::optional<std::size_t> findGroup(std::string_view name) const;

    // Frames of the group that starts at `firstFrame`.
    [[nodiscard]] std::span<const SpriteFrame> group(std::size_t firstFrame) const;

private:
    std::vector<SpriteFrame> m_frames;
    std::vector<std::uint16_t> m_groupIndex;
};

} // namespace mm6r::data
