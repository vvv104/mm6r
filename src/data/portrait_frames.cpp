#include "mm6r/data/portrait_frames.h"

#include "mm6r/data/binary_reader.h"

#include <string>
#include <utility>

namespace mm6r::data {

core::Result<PortraitFrames> PortraitFrames::parse(std::span<const std::byte> bytes, std::string_view name) {
    BinaryReader reader(bytes, std::string(name));
    const auto count = reader.read<std::uint32_t>();
    if (!count) {
        return count.error();
    }
    PortraitFrames out;
    for (std::uint32_t i = 0; i < count.value(); ++i) {
        PortraitFrame frame;
        for (auto* field : {&frame.expression, &frame.image, &frame.length, &frame.total, &frame.flags}) {
            const auto value = reader.read<std::uint16_t>();
            if (!value) {
                return value.error();
            }
            *field = value.value();
        }
        out.m_records.push_back(frame);
    }
    return out;
}

const PortraitFrame* PortraitFrames::first(int expression) const noexcept {
    std::size_t found = 1;
    for (std::size_t i = 1; i < m_records.size(); ++i) {
        if (std::cmp_equal(m_records[i].expression, expression)) {
            found = i;
            break;
        }
    }
    return found < m_records.size() ? &m_records[found] : nullptr;
}

int PortraitFrames::length(int expression) const noexcept {
    const auto* frame = first(expression);
    if (frame == nullptr) {
        return 0;
    }
    return frame->total != 0 ? frame->total : frame->length;
}

int PortraitFrames::image(int expression, std::int64_t sixteenths) const noexcept {
    const auto* frame = first(expression);
    if (frame == nullptr) {
        return 0;
    }
    if ((frame->flags & kGoesOn) == 0 || frame->total == 0) {
        return frame->image;
    }
    // Along the group to the record the time falls in.
    auto at = sixteenths % frame->total;
    const auto* end = m_records.data() + m_records.size();
    for (const auto* record = frame; record < end; ++record) {
        if (std::cmp_less(at, record->length) || (record->flags & kGoesOn) == 0) {
            return record->image;
        }
        at -= record->length;
    }
    return frame->image;
}

} // namespace mm6r::data
