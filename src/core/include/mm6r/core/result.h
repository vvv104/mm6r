#pragma once

#include <cassert>
#include <string>
#include <utility>
#include <variant>

namespace mm6r::core {

// An expected failure: a message plus where it happened (file, offset,
// JSON path...). Fatal conditions use assertions instead.
struct Error {
    std::string message;
    std::string context;
};

// Either a value or an Error. Stand-in for std::expected until the project
// moves to C++23.
template <class T>
class [[nodiscard]] Result {
public:
    Result(T value) : m_storage(std::in_place_index<0>, std::move(value)) {}
    Result(Error error) : m_storage(std::in_place_index<1>, std::move(error)) {}

    [[nodiscard]] bool ok() const noexcept { return m_storage.index() == 0; }
    explicit operator bool() const noexcept { return ok(); }

    [[nodiscard]] T& value() & {
        assert(ok());
        return std::get<0>(m_storage);
    }
    [[nodiscard]] const T& value() const& {
        assert(ok());
        return std::get<0>(m_storage);
    }
    [[nodiscard]] T&& value() && {
        assert(ok());
        return std::get<0>(std::move(m_storage));
    }

    [[nodiscard]] const Error& error() const {
        assert(!ok());
        return std::get<1>(m_storage);
    }

private:
    std::variant<T, Error> m_storage;
};

// Result of an operation that produces no value.
template <>
class [[nodiscard]] Result<void> {
public:
    Result() = default;
    Result(Error error) : m_error(std::move(error)), m_failed(true) {}

    [[nodiscard]] bool ok() const noexcept { return !m_failed; }
    explicit operator bool() const noexcept { return ok(); }

    [[nodiscard]] const Error& error() const {
        assert(!ok());
        return m_error;
    }

private:
    Error m_error;
    bool m_failed = false;
};

[[nodiscard]] inline Error makeError(std::string message, std::string context = {}) {
    return Error{std::move(message), std::move(context)};
}

} // namespace mm6r::core
