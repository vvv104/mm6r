#pragma once

#include "mm6r/core/result.h"

#include <cstddef>
#include <filesystem>
#include <span>

namespace mm6r::core {

// Read-only memory mapping of a whole file. The bytes stay valid while the
// object lives; moving it keeps the same mapping.
class MappedFile {
public:
    static Result<MappedFile> open(const std::filesystem::path& path);

    MappedFile(MappedFile&& other) noexcept;
    MappedFile& operator=(MappedFile&& other) noexcept;
    MappedFile(const MappedFile&) = delete;
    MappedFile& operator=(const MappedFile&) = delete;
    ~MappedFile();

    [[nodiscard]] std::span<const std::byte> bytes() const noexcept { return {m_data, m_size}; }

private:
    MappedFile() = default;
    void release() noexcept;

    const std::byte* m_data = nullptr;
    std::size_t m_size = 0;
#if defined(_WIN32)
    void* m_mapping = nullptr; // HANDLE of the file mapping object
#endif
};

} // namespace mm6r::core
