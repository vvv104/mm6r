#include "mm6r/core/mapped_file.h"

#include <string>
#include <system_error>
#include <utility>

#if defined(_WIN32)
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace mm6r::core {

namespace {

Error systemError(std::string_view what, int code, const std::filesystem::path& path) {
    return makeError(std::string(what) + ": " + std::system_category().message(code), path.generic_string());
}

} // namespace

#if defined(_WIN32)

Result<MappedFile> MappedFile::open(const std::filesystem::path& path) {
    // Share writing too: the original game keeps its archives open while it runs.
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return systemError("cannot open file", static_cast<int>(GetLastError()), path);
    }
    LARGE_INTEGER size{};
    if (GetFileSizeEx(file, &size) == 0) {
        const auto code = static_cast<int>(GetLastError());
        CloseHandle(file);
        return systemError("cannot get file size", code, path);
    }
    MappedFile mapped;
    if (size.QuadPart == 0) {
        CloseHandle(file);
        return mapped;
    }
    HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    const auto mappingError = static_cast<int>(GetLastError());
    CloseHandle(file); // the mapping keeps the file open
    if (mapping == nullptr) {
        return systemError("cannot map file", mappingError, path);
    }
    void* view = MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0);
    if (view == nullptr) {
        const auto code = static_cast<int>(GetLastError());
        CloseHandle(mapping);
        return systemError("cannot map file", code, path);
    }
    mapped.m_mapping = mapping;
    mapped.m_data = static_cast<const std::byte*>(view);
    mapped.m_size = static_cast<std::size_t>(size.QuadPart);
    return mapped;
}

void MappedFile::release() noexcept {
    if (m_data != nullptr) {
        UnmapViewOfFile(m_data);
    }
    if (m_mapping != nullptr) {
        CloseHandle(m_mapping);
    }
    m_data = nullptr;
    m_size = 0;
    m_mapping = nullptr;
}

MappedFile::MappedFile(MappedFile&& other) noexcept
    : m_data(std::exchange(other.m_data, nullptr)), m_size(std::exchange(other.m_size, 0)),
      m_mapping(std::exchange(other.m_mapping, nullptr)) {}

MappedFile& MappedFile::operator=(MappedFile&& other) noexcept {
    if (this != &other) {
        release();
        m_data = std::exchange(other.m_data, nullptr);
        m_size = std::exchange(other.m_size, 0);
        m_mapping = std::exchange(other.m_mapping, nullptr);
    }
    return *this;
}

#else

Result<MappedFile> MappedFile::open(const std::filesystem::path& path) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return systemError("cannot open file", errno, path);
    }
    struct stat info{};
    if (::fstat(fd, &info) != 0) {
        const int code = errno;
        ::close(fd);
        return systemError("cannot get file size", code, path);
    }
    MappedFile mapped;
    if (info.st_size == 0) {
        ::close(fd);
        return mapped;
    }
    const auto size = static_cast<std::size_t>(info.st_size);
    void* view = ::mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
    const int code = errno;
    ::close(fd); // the mapping keeps the file open
    if (view == MAP_FAILED) {
        return systemError("cannot map file", code, path);
    }
    mapped.m_data = static_cast<const std::byte*>(view);
    mapped.m_size = size;
    return mapped;
}

void MappedFile::release() noexcept {
    if (m_data != nullptr) {
        ::munmap(const_cast<std::byte*>(m_data), m_size);
    }
    m_data = nullptr;
    m_size = 0;
}

MappedFile::MappedFile(MappedFile&& other) noexcept
    : m_data(std::exchange(other.m_data, nullptr)), m_size(std::exchange(other.m_size, 0)) {}

MappedFile& MappedFile::operator=(MappedFile&& other) noexcept {
    if (this != &other) {
        release();
        m_data = std::exchange(other.m_data, nullptr);
        m_size = std::exchange(other.m_size, 0);
    }
    return *this;
}

#endif

MappedFile::~MappedFile() {
    release();
}

} // namespace mm6r::core
