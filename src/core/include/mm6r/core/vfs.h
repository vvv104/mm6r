#pragma once

#include "mm6r/core/result.h"

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::core {

// Virtual file system over mounted directories.
//
// Virtual paths use '/' as the separator and are case-insensitive, because the
// original game files come with inconsistent letter case. A directory mounted
// later takes precedence over one mounted earlier.
class Vfs {
public:
    // Mounts a host directory as a root of the virtual tree.
    Result<void> mountDirectory(const std::filesystem::path& directory);

    [[nodiscard]] bool exists(std::string_view virtualPath) const;

    // Host path of the file the virtual path resolves to.
    [[nodiscard]] Result<std::filesystem::path> resolve(std::string_view virtualPath) const;

    // Whole file contents.
    [[nodiscard]] Result<std::vector<std::byte>> readFile(std::string_view virtualPath) const;

private:
    std::vector<std::filesystem::path> m_roots;
};

} // namespace mm6r::core
