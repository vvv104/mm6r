#include "mm6r/data/sprite_frames.h"

#include "mm6r/data/binary_reader.h"

#include <algorithm>
#include <format>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kFrameSize = 56;

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

// Three-way comparison of names ignoring ASCII case.
int compareIgnoreCase(std::string_view a, std::string_view b) {
    const std::size_t common = std::min(a.size(), b.size());
    for (std::size_t i = 0; i < common; ++i) {
        const char x = lowerAscii(a[i]);
        const char y = lowerAscii(b[i]);
        if (x != y) {
            return x < y ? -1 : 1;
        }
    }
    if (a.size() == b.size()) {
        return 0;
    }
    return a.size() < b.size() ? -1 : 1;
}

} // namespace

SpriteFrame::View SpriteFrame::view(int direction) const {
    if (singleImage()) {
        return View{.sprite = sprite, .mirrored = false};
    }
    const int clamped = std::clamp(direction, 0, 7);
    const int image = clamped <= 4 ? clamped : 8 - clamped;
    const bool mirrored = (flags & (1u << (8u + static_cast<unsigned>(clamped)))) != 0;
    return View{.sprite = sprite + std::to_string(image), .mirrored = mirrored};
}

std::size_t frameAt(std::span<const SpriteFrame> group, std::int64_t time) {
    std::int64_t total = 0;
    for (const auto& frame : group) {
        total += std::max<std::int64_t>(frame.time, 0);
    }
    if (total == 0) {
        return 0;
    }
    std::int64_t remaining = ((time % total) + total) % total;
    for (std::size_t i = 0; i < group.size(); ++i) {
        const std::int64_t frameTime = std::max<std::int64_t>(group[i].time, 0);
        if (remaining < frameTime) {
            return i;
        }
        remaining -= frameTime;
    }
    return 0; // not reached: remaining < total
}

Result<SpriteFrameTable> SpriteFrameTable::parse(std::span<const std::byte> bytes) {
    BinaryReader reader(bytes, "dsft.bin");
    const auto frameCount = reader.read<std::uint32_t>();
    const auto groupCount = reader.read<std::uint32_t>();
    if (!frameCount || !groupCount) {
        return makeError("truncated frame table header", "dsft.bin");
    }
    const std::size_t expected =
        8 + (std::size_t{frameCount.value()} * kFrameSize) + (2 * std::size_t{groupCount.value()});
    if (bytes.size() != expected) {
        return makeError(std::format("size {} does not match {} frames and {} groups", bytes.size(),
                                     frameCount.value(), groupCount.value()),
                         "dsft.bin");
    }

    SpriteFrameTable table;
    table.m_frames.reserve(frameCount.value());
    for (std::uint32_t i = 0; i < frameCount.value(); ++i) {
        SpriteFrame frame;
        frame.group = reader.readFixedString(12).value();
        frame.sprite = reader.readFixedString(12).value();
        (void)reader.skip(16); // run-time sprite ids
        frame.scale = reader.read<std::int32_t>().value();
        frame.flags = reader.read<std::uint16_t>().value();
        frame.glowRadius = reader.read<std::int16_t>().value();
        frame.paletteId = reader.read<std::int16_t>().value();
        (void)reader.skip(2); // run-time palette index
        frame.time = reader.read<std::int16_t>().value();
        frame.totalTime = reader.read<std::int16_t>().value();
        table.m_frames.push_back(std::move(frame));
    }
    table.m_groupIndex.reserve(groupCount.value());
    for (std::uint32_t g = 0; g < groupCount.value(); ++g) {
        const std::uint16_t first = reader.read<std::uint16_t>().value();
        if (first >= table.m_frames.size() || !table.m_frames[first].first()) {
            return makeError(std::format("group index {} does not point at a first frame", first),
                             "dsft.bin");
        }
        table.m_groupIndex.push_back(first);
    }
    return table;
}

std::optional<std::size_t> SpriteFrameTable::findGroup(std::string_view name) const {
    const auto lessIgnoreCase = [](std::string_view a, std::string_view b) {
        return compareIgnoreCase(a, b) < 0;
    };
    const auto groupName = [this](std::uint16_t frame) { return std::string_view(m_frames[frame].group); };
    const auto it = std::ranges::lower_bound(m_groupIndex, name, lessIgnoreCase, groupName);
    if (it == m_groupIndex.end() || compareIgnoreCase(m_frames[*it].group, name) != 0) {
        return std::nullopt;
    }
    return *it;
}

std::span<const SpriteFrame> SpriteFrameTable::group(std::size_t firstFrame) const {
    if (firstFrame >= m_frames.size()) {
        return {};
    }
    std::size_t end = firstFrame;
    while (end < m_frames.size() && m_frames[end].hasMore()) {
        ++end;
    }
    end = std::min(end + 1, m_frames.size());
    return std::span<const SpriteFrame>(m_frames).subspan(firstFrame, end - firstFrame);
}

} // namespace mm6r::data
