#include "mm6r/data/texture_frames.h"

#include "mm6r/data/binary_reader.h"

#include <algorithm>
#include <format>

#include "frame_timing.h"

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kFrameSize = 20;
constexpr std::string_view kSource = "dtft.bin";

} // namespace

std::size_t frameAt(std::span<const TextureFrame> animation, std::int64_t time) {
    return detail::loopedFrameAt(animation, time);
}

Result<TextureFrameTable> TextureFrameTable::parse(std::span<const std::byte> bytes) {
    BinaryReader reader(bytes, std::string(kSource));
    const auto count = reader.read<std::uint32_t>();
    if (!count) {
        return makeError("truncated frame table header", std::string(kSource));
    }
    const std::size_t expected = 4 + (std::size_t{count.value()} * kFrameSize);
    if (bytes.size() != expected) {
        return makeError(std::format("size {} does not match {} frames", bytes.size(), count.value()),
                         std::string(kSource));
    }

    TextureFrameTable table;
    table.m_frames.reserve(count.value());
    for (std::uint32_t i = 0; i < count.value(); ++i) {
        TextureFrame frame;
        frame.texture = reader.readFixedString(12).value();
        (void)reader.skip(2); // run-time texture id
        frame.time = reader.read<std::int16_t>().value();
        frame.totalTime = reader.read<std::int16_t>().value();
        frame.flags = reader.read<std::uint16_t>().value();
        table.m_frames.push_back(std::move(frame));
    }
    return table;
}

std::optional<std::size_t> TextureFrameTable::findAnimation(std::string_view texture) const {
    const auto it = std::ranges::find_if(m_frames, [texture](const TextureFrame& frame) {
        return frame.first() && detail::equalIgnoreCase(frame.texture, texture);
    });
    if (it == m_frames.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(it - m_frames.begin());
}

std::span<const TextureFrame> TextureFrameTable::animation(std::size_t firstFrame) const {
    if (firstFrame >= m_frames.size()) {
        return {};
    }
    std::size_t end = firstFrame;
    while (end < m_frames.size() && m_frames[end].hasMore()) {
        ++end;
    }
    end = std::min(end + 1, m_frames.size());
    return std::span<const TextureFrame>(m_frames).subspan(firstFrame, end - firstFrame);
}

} // namespace mm6r::data
