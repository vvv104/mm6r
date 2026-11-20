#pragma once

// Internal to the data module: BinaryReader that remembers the first failure,
// so a record can be read field by field and checked once.

#include "mm6r/core/result.h"
#include "mm6r/data/binary_reader.h"

#include <cstddef>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace mm6r::data {

class RecordReader {
public:
    RecordReader(std::span<const std::byte> bytes, const std::string& source)
        : m_reader(bytes, source), m_source(source) {}

    template <typename T>
    T get() {
        if (m_error) {
            return T{};
        }
        auto value = m_reader.read<T>();
        if (!value) {
            m_error = value.error();
            return T{};
        }
        return value.value();
    }

    std::string text(std::size_t length) {
        if (m_error) {
            return {};
        }
        auto value = m_reader.readFixedString(length);
        if (!value) {
            m_error = value.error();
            return {};
        }
        return std::move(value).value();
    }

    std::span<const std::byte> bytes(std::size_t count) {
        if (m_error) {
            return {};
        }
        auto value = m_reader.readBytes(count);
        if (!value) {
            m_error = value.error();
            return {};
        }
        return value.value();
    }

    void skip(std::size_t count) { (void)bytes(count); }

    // A record count, checked against the bytes left so that garbage cannot
    // make the parser allocate without bound.
    std::size_t count(std::size_t recordSize, const char* what) {
        const auto value = get<std::uint32_t>();
        if (!m_error && std::size_t{value} * recordSize > m_reader.remaining()) {
            fail(std::format("{} count {} exceeds the data", what, value));
        }
        return m_error ? 0 : value;
    }

    void fail(std::string message) {
        if (!m_error) {
            m_error = core::makeError(std::move(message), m_source);
        }
    }

    [[nodiscard]] bool failed() const { return m_error.has_value(); }
    [[nodiscard]] const core::Error& error() const { return *m_error; }
    [[nodiscard]] std::size_t position() const { return m_reader.position(); }
    [[nodiscard]] bool atEnd() const { return m_reader.atEnd(); }

private:
    BinaryReader m_reader;
    std::optional<core::Error> m_error;
    std::string m_source;
};

} // namespace mm6r::data
