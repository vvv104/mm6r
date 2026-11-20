#pragma once

#include <filesystem>
#include <fstream>
#include <random>
#include <span>
#include <string>
#include <string_view>

namespace mm6r::test {

// A unique temporary directory, removed with everything in it on destruction.
class TempDir {
public:
    TempDir() {
        std::random_device device;
        m_path = std::filesystem::temp_directory_path() / ("mm6r-test-" + std::to_string(device()));
        std::filesystem::create_directories(m_path);
    }
    ~TempDir() {
        std::error_code ignored;
        std::filesystem::remove_all(m_path, ignored);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const { return m_path; }

    // Writes a file under the directory, creating parent directories.
    void write(const std::filesystem::path& relative, std::string_view contents) const {
        const std::filesystem::path full = m_path / relative;
        std::filesystem::create_directories(full.parent_path());
        std::ofstream out(full, std::ios::binary);
        out.write(contents.data(), static_cast<std::streamsize>(contents.size()));
    }

    void write(const std::filesystem::path& relative, std::span<const std::byte> contents) const {
        write(relative, std::string_view(reinterpret_cast<const char*>(contents.data()), contents.size()));
    }

private:
    std::filesystem::path m_path;
};

} // namespace mm6r::test
