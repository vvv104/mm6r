#pragma once

#include <cstdlib>
#include <filesystem>
#include <optional>
#include <string>

namespace mm6r::test {

// Directory with the player's original game data, from MM6R_DATA_PATH.
// Tests that need it are skipped when the variable is not set.
inline std::optional<std::filesystem::path> dataPath() {
    std::string value;
#if defined(_MSC_VER)
    char* buffer = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&buffer, &length, "MM6R_DATA_PATH") == 0 && buffer != nullptr) {
        value = buffer;
    }
    std::free(buffer);
#else
    if (const char* env = std::getenv("MM6R_DATA_PATH")) {
        value = env;
    }
#endif
    if (value.empty()) {
        return std::nullopt;
    }
    return std::filesystem::path(value);
}

inline bool hasData() {
    return dataPath().has_value();
}

} // namespace mm6r::test
