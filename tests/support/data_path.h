#pragma once

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>

namespace mm6r::test {

// The value of an environment variable; empty if it is not set.
inline std::string environment(const char* name) {
    std::string value;
#if defined(_MSC_VER)
    char* buffer = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&buffer, &length, name) == 0 && buffer != nullptr) {
        value = buffer;
    }
    std::free(buffer);
#else
    if (const char* env = std::getenv(name)) {
        value = env;
    }
#endif
    return value;
}

// Directory with the player's original game data, from MM6R_DATA_PATH.
// Tests that need it are skipped when the variable is not set.
inline std::optional<std::filesystem::path> dataPath() {
    const auto value = environment("MM6R_DATA_PATH");
    if (value.empty()) {
        return std::nullopt;
    }
    return std::filesystem::path(value);
}

inline bool hasData() {
    return dataPath().has_value();
}

// Directory with saves of the original (*.mm6), from MM6R_SAVES_PATH.
// Tests that need them are skipped when the variable is not set.
inline std::optional<std::filesystem::path> savesPath() {
    const auto value = environment("MM6R_SAVES_PATH");
    if (value.empty()) {
        return std::nullopt;
    }
    return std::filesystem::path(value);
}

inline bool hasSaves() {
    return savesPath().has_value();
}

} // namespace mm6r::test
