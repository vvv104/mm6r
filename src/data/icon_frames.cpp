#include "mm6r/data/icon_frames.h"

#include "mm6r/data/binary_reader.h"

#include <algorithm>
#include <format>

#include "frame_timing.h"

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kFrameSize = 32;
constexpr std::size_t kNameSize = 12;
constexpr std::string_view kSource = "dift.bin";

} // namespace

Result<IconFrameTable> IconFrameTable::parse(std::span<const std::byte> bytes) {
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
    IconFrameTable table;
    table.m_frames.reserve(count.value());
    for (std::uint32_t i = 0; i < count.value(); ++i) {
        IconFrame frame;
        frame.group = reader.readFixedString(kNameSize).value();
        frame.icon = reader.readFixedString(kNameSize).value();
        frame.time = reader.read<std::int16_t>().value();
        frame.totalTime = reader.read<std::int16_t>().value();
        frame.flags = reader.read<std::uint16_t>().value();
        (void)reader.skip(2); // run-time icon id
        table.m_frames.push_back(std::move(frame));
    }
    return table;
}

std::span<const IconFrame> IconFrameTable::group(std::string_view name) const {
    const auto first = std::ranges::find_if(m_frames, [name](const IconFrame& frame) {
        return (frame.flags & IconFrame::kFirst) != 0 && detail::equalIgnoreCase(frame.group, name);
    });
    if (first == m_frames.end()) {
        return {};
    }
    auto end = first;
    while (end != m_frames.end() && (end->flags & IconFrame::kHasMore) != 0) {
        ++end;
    }
    if (end != m_frames.end()) {
        ++end;
    }
    return std::span<const IconFrame>(m_frames).subspan(static_cast<std::size_t>(first - m_frames.begin()),
                                                        static_cast<std::size_t>(end - first));
}

} // namespace mm6r::data
