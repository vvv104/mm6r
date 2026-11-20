#include "mm6r/core/vfs.h"

#include <algorithm>
#include <fstream>
#include <optional>
#include <ranges>
#include <system_error>
#include <utility>

namespace mm6r::core {

namespace fs = std::filesystem;

namespace {

char toLowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

// UTF-8 names compared with ASCII case folding; other bytes must match.
bool equalsIgnoreCase(std::string_view a, std::u8string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (toLowerAscii(a[i]) != toLowerAscii(static_cast<char>(b[i]))) {
            return false;
        }
    }
    return true;
}

// Splits a virtual path into components. Rejects absolute paths, parent
// references and host-specific separators, so a path cannot leave its root.
std::optional<std::vector<std::string_view>> splitVirtualPath(std::string_view path) {
    if (path.empty() || path.front() == '/') {
        return std::nullopt;
    }
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    while (start <= path.size()) {
        const std::size_t end = std::min(path.find('/', start), path.size());
        const std::string_view part = path.substr(start, end - start);
        if (part == "..") {
            return std::nullopt;
        }
        if (part.find_first_of("\\:") != std::string_view::npos) {
            return std::nullopt;
        }
        if (!part.empty() && part != ".") {
            parts.push_back(part);
        }
        start = end + 1;
    }
    if (parts.empty()) {
        return std::nullopt;
    }
    return parts;
}

// Finds a child of `directory` whose name matches `name` ignoring case.
std::optional<fs::path> findChild(const fs::path& directory, std::string_view name) {
    std::error_code error;
    for (fs::directory_iterator it(directory, error), end; !error && it != end; it.increment(error)) {
        const fs::path& child = it->path();
        if (equalsIgnoreCase(name, child.filename().u8string())) {
            return child;
        }
    }
    return std::nullopt;
}

} // namespace

Result<void> Vfs::mountDirectory(const fs::path& directory) {
    std::error_code error;
    if (!fs::is_directory(directory, error)) {
        return makeError("not a directory", directory.generic_string());
    }
    fs::path absolute = fs::absolute(directory, error);
    if (error) {
        return makeError("cannot resolve directory: " + error.message(), directory.generic_string());
    }
    m_roots.push_back(std::move(absolute));
    return {};
}

bool Vfs::exists(std::string_view virtualPath) const {
    return resolve(virtualPath).ok();
}

Result<fs::path> Vfs::resolve(std::string_view virtualPath) const {
    const auto parts = splitVirtualPath(virtualPath);
    if (!parts) {
        return makeError("invalid virtual path", std::string(virtualPath));
    }
    for (const fs::path& root : std::views::reverse(m_roots)) {
        std::optional<fs::path> current = root;
        for (const std::string_view part : *parts) {
            current = findChild(*current, part);
            if (!current) {
                break;
            }
        }
        std::error_code error;
        if (current && fs::is_regular_file(*current, error)) {
            return *current;
        }
    }
    return makeError("file not found", std::string(virtualPath));
}

Result<std::vector<std::byte>> Vfs::readFile(std::string_view virtualPath) const {
    auto path = resolve(virtualPath);
    if (!path) {
        return path.error();
    }
    std::error_code error;
    const auto size = fs::file_size(path.value(), error);
    if (error) {
        return makeError("cannot get file size: " + error.message(), std::string(virtualPath));
    }
    std::ifstream in(path.value(), std::ios::binary);
    if (!in) {
        return makeError("cannot open file", std::string(virtualPath));
    }
    std::vector<std::byte> bytes(static_cast<std::size_t>(size));
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (std::cmp_not_equal(in.gcount(), size)) {
        return makeError("short read", std::string(virtualPath));
    }
    return bytes;
}

} // namespace mm6r::core
