#pragma once

#include "mm6r/core/result.h"

#include <concepts>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>

namespace mm6r::data {

// Sequential little-endian reader over a byte buffer with bounds checking.
// Every read past the end fails with an error that names the source and the
// offset; the position does not move on failure. The reader does not own the
// buffer.
class BinaryReader {
public:
    // `source` names the data in error messages (a file name, an archive
    // entry...).
    explicit BinaryReader(std::span<const std::byte> data, std::string source = {});

    [[nodiscard]] std::size_t size() const noexcept { return m_data.size(); }
    [[nodiscard]] std::size_t position() const noexcept { return m_position; }
    [[nodiscard]] std::size_t remaining() const noexcept { return m_data.size() - m_position; }
    [[nodiscard]] bool atEnd() const noexcept { return m_position == m_data.size(); }

    // Moves to an absolute offset; the end of the buffer is a valid position.
    core::Result<void> seek(std::size_t offset);
    core::Result<void> skip(std::size_t count);

    // Fixed-width integer in little-endian byte order.
    template <std::integral T>
        requires(!std::same_as<T, bool>)
    core::Result<T> read();

    // IEEE 754 single precision, little-endian.
    core::Result<float> readFloat();

    // View of the next `count` bytes; valid while the buffer lives.
    core::Result<std::span<const std::byte>> readBytes(std::size_t count);

    // Fixed-size text field: `length` bytes, cut at the first NUL.
    core::Result<std::string> readFixedString(std::size_t length);

    // Independent reader over [offset, offset + length) of this buffer. Its
    // positions are relative to `offset`; errors keep the absolute offset.
    [[nodiscard]] core::Result<BinaryReader> subReader(std::size_t offset, std::size_t length) const;

private:
    BinaryReader(std::span<const std::byte> data, std::string source, std::size_t baseOffset);

    [[nodiscard]] core::Error outOfBounds(std::string_view what, std::size_t offset, std::size_t count) const;

    std::span<const std::byte> m_data;
    std::string m_source;
    std::size_t m_position = 0;
    std::size_t m_baseOffset = 0; // offset of m_data inside the root buffer
};

template <std::integral T>
    requires(!std::same_as<T, bool>)
core::Result<T> BinaryReader::read() {
    auto bytes = readBytes(sizeof(T));
    if (!bytes) {
        return bytes.error();
    }
    using Unsigned = std::make_unsigned_t<T>;
    Unsigned value = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i) {
        const auto byte = static_cast<Unsigned>(std::to_integer<unsigned>(bytes.value()[i]));
        value = static_cast<Unsigned>(value | static_cast<Unsigned>(byte << (8 * i)));
    }
    return static_cast<T>(value);
}

} // namespace mm6r::data
