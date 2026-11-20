#include "mm6r/data/binary_reader.h"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <format>
#include <iterator>
#include <utility>

namespace mm6r::data {

BinaryReader::BinaryReader(std::span<const std::byte> data, std::string source)
    : BinaryReader(data, std::move(source), 0) {}

BinaryReader::BinaryReader(std::span<const std::byte> data, std::string source, std::size_t baseOffset)
    : m_data(data), m_source(std::move(source)), m_baseOffset(baseOffset) {}

core::Error BinaryReader::outOfBounds(std::string_view what, std::size_t offset, std::size_t count) const {
    return core::makeError(
        std::format("{} of {} byte(s) is out of bounds (size {})", what, count, m_data.size()),
        std::format("{} @ {:#x}", m_source.empty() ? "<buffer>" : m_source, m_baseOffset + offset));
}

core::Result<void> BinaryReader::seek(std::size_t offset) {
    if (offset > m_data.size()) {
        return outOfBounds("seek", offset, 0);
    }
    m_position = offset;
    return {};
}

core::Result<void> BinaryReader::skip(std::size_t count) {
    if (count > remaining()) {
        return outOfBounds("skip", m_position, count);
    }
    m_position += count;
    return {};
}

core::Result<float> BinaryReader::readFloat() {
    auto bits = read<std::uint32_t>();
    if (!bits) {
        return bits.error();
    }
    return std::bit_cast<float>(bits.value());
}

core::Result<std::span<const std::byte>> BinaryReader::readBytes(std::size_t count) {
    if (count > remaining()) {
        return outOfBounds("read", m_position, count);
    }
    const auto view = m_data.subspan(m_position, count);
    m_position += count;
    return view;
}

core::Result<std::string> BinaryReader::readFixedString(std::size_t length) {
    auto field = readBytes(length);
    if (!field) {
        return field.error();
    }
    const auto& bytes = field.value();
    const auto text =
        bytes.first(static_cast<std::size_t>(std::ranges::find(bytes, std::byte{0}) - bytes.begin()));
    std::string result;
    result.reserve(text.size());
    std::ranges::transform(text, std::back_inserter(result),
                           [](std::byte b) { return static_cast<char>(b); });
    return result;
}

core::Result<BinaryReader> BinaryReader::subReader(std::size_t offset, std::size_t length) const {
    if (offset > m_data.size() || length > m_data.size() - offset) {
        return outOfBounds("sub-range", offset, length);
    }
    return BinaryReader(m_data.subspan(offset, length), m_source, m_baseOffset + offset);
}

} // namespace mm6r::data
