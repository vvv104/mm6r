// Packer plugin of Total Commander: the archives and saves of the original
// game open as directories (read only), their files unpacked by GameContainer.

#include "mm6r/tools/game_container.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <windows.h>

#include "wcx.h"

namespace {

namespace wcx = mm6r::wcx;
using mm6r::tools::GameContainer;
using mm6r::tools::PictureForm;

struct OpenedArchive {
    GameContainer container;
    std::filesystem::path path;
    int time = 0;
    std::size_t next = 0; // the file whose header is read next
    wcx::ProgressCall<char> progress = nullptr;
    wcx::ProgressCall<wchar_t> progressWide = nullptr;
};

OpenedArchive& opened(HANDLE handle) {
    return *static_cast<OpenedArchive*>(handle);
}

// The archive's own time: its files have none.
int dosTimeOf(const std::filesystem::path& path) {
    WIN32_FILE_ATTRIBUTE_DATA data{};
    FILETIME local{};
    WORD date = 0;
    WORD time = 0;
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) == 0 ||
        FileTimeToLocalFileTime(&data.ftLastWriteTime, &local) == 0 ||
        FileTimeToDosDateTime(&local, &date, &time) == 0) {
        return 0;
    }
    return static_cast<int>((std::uint32_t{date} << 16U) | time);
}

// No exception may leave a function Total Commander calls.
template <class Call>
int guarded(Call call) noexcept {
    try {
        return call();
    } catch (const std::bad_alloc&) {
        return wcx::kNoMemory;
    } catch (const std::exception&) {
        return wcx::kBadData;
    }
}

template <class Char>
HANDLE openArchive(wcx::OpenArchiveData<Char>* data) noexcept {
    HANDLE handle = nullptr;
    data->openResult = guarded([&] {
        std::filesystem::path path(data->archiveName);
        auto container = GameContainer::open(path, PictureForm::Bmp);
        if (!container) {
            return wcx::kUnknownFormat;
        }
        const int time = dosTimeOf(path);
        handle = std::make_unique<OpenedArchive>(OpenedArchive{.container = std::move(container).value(),
                                                               .path = std::move(path),
                                                               .time = time})
                     .release();
        return wcx::kSuccess;
    });
    return handle;
}

template <class Char, std::size_t Size>
void putText(Char (&field)[Size], const std::basic_string<Char>& text) {
    const std::size_t length = std::min(text.size(), Size - 1);
    std::copy_n(text.begin(), length, field);
    field[length] = Char{};
}

// The header's fields every form of it has; false after the last file.
template <class Char, class Header>
int readHeader(HANDLE handle, Header* header) noexcept {
    return guarded([&] {
        const auto& archive = opened(handle);
        const auto files = archive.container.files();
        if (archive.next >= files.size()) {
            return wcx::kEndArchive;
        }
        const auto& file = files[archive.next];
        putText(header->archiveName, archive.path.string<Char>());
        putText(header->fileName, std::basic_string<Char>(file.name.begin(), file.name.end()));
        header->flags = 0;
        header->hostSystem = 0;
        header->crc = 0;
        header->time = archive.time;
        header->unpackVersion = 0;
        header->method = 0;
        header->attributes = wcx::kAttributeArchive;
        if constexpr (requires { header->packedSizeHigh; }) {
            header->packedSize = static_cast<std::uint32_t>(file.storedSize);
            header->packedSizeHigh = static_cast<std::uint32_t>(file.storedSize >> 32U);
            header->unpackedSize = static_cast<std::uint32_t>(file.size);
            header->unpackedSizeHigh = static_cast<std::uint32_t>(file.size >> 32U);
        } else {
            constexpr std::uint64_t kMost = std::numeric_limits<int>::max();
            header->packedSize = static_cast<int>(std::min(file.storedSize, kMost));
            header->unpackedSize = static_cast<int>(std::min(file.size, kMost));
        }
        return wcx::kSuccess;
    });
}

bool goesOn(const OpenedArchive& archive, const std::filesystem::path& target, std::size_t size) {
    const int done = static_cast<int>(std::min<std::size_t>(size, std::numeric_limits<int>::max()));
    if (archive.progressWide != nullptr) {
        auto name = target.wstring();
        return archive.progressWide(name.data(), done) != 0;
    }
    if (archive.progress != nullptr) {
        auto name = target.string();
        return archive.progress(name.data(), done) != 0;
    }
    return true;
}

template <class Char>
int processFile(HANDLE handle, int operation, const Char* directory, const Char* name) noexcept {
    return guarded([&] {
        auto& archive = opened(handle);
        const std::size_t index = archive.next++;
        if (operation == wcx::kSkip) {
            return wcx::kSuccess;
        }
        const auto bytes = archive.container.read(index);
        if (!bytes) {
            return wcx::kBadData;
        }
        std::filesystem::path target;
        if (directory != nullptr) {
            target = directory;
        }
        if (name != nullptr) {
            target /= name;
        }
        if (operation == wcx::kExtract) {
            std::ofstream file(target, std::ios::binary);
            if (!file) {
                return wcx::kCannotCreate;
            }
            file.write(reinterpret_cast<const char*>(bytes.value().data()),
                       static_cast<std::streamsize>(bytes.value().size()));
            file.close();
            if (!file) {
                return wcx::kCannotWrite;
            }
        }
        return goesOn(archive, target, bytes.value().size()) ? wcx::kSuccess : wcx::kAborted;
    });
}

template <class Char>
BOOL canHandle(const Char* name) noexcept {
    return guarded([&] {
               return GameContainer::open(std::filesystem::path(name), PictureForm::Bmp).ok()
                          ? wcx::kSuccess
                          : wcx::kUnknownFormat;
           }) == wcx::kSuccess
               ? TRUE
               : FALSE;
}

} // namespace

extern "C" {

HANDLE __stdcall OpenArchive(wcx::OpenArchiveData<char>* data) {
    return openArchive(data);
}

HANDLE __stdcall OpenArchiveW(wcx::OpenArchiveData<wchar_t>* data) {
    return openArchive(data);
}

int __stdcall ReadHeader(HANDLE handle, wcx::Header* header) {
    return readHeader<char>(handle, header);
}

int __stdcall ReadHeaderEx(HANDLE handle, wcx::HeaderEx<char>* header) {
    return readHeader<char>(handle, header);
}

int __stdcall ReadHeaderExW(HANDLE handle, wcx::HeaderEx<wchar_t>* header) {
    return readHeader<wchar_t>(handle, header);
}

int __stdcall ProcessFile(HANDLE handle, int operation, char* directory, char* name) {
    return processFile(handle, operation, directory, name);
}

int __stdcall ProcessFileW(HANDLE handle, int operation, wchar_t* directory, wchar_t* name) {
    return processFile(handle, operation, directory, name);
}

int __stdcall CloseArchive(HANDLE handle) {
    const std::unique_ptr<OpenedArchive> archive(static_cast<OpenedArchive*>(handle));
    return wcx::kSuccess;
}

// The archives are of one volume each.
void __stdcall SetChangeVolProc(HANDLE /*handle*/, void* /*call*/) {}

void __stdcall SetChangeVolProcW(HANDLE /*handle*/, void* /*call*/) {}

// Also called with no archive, for packing, which there is none of.
void __stdcall SetProcessDataProc(HANDLE handle, wcx::ProgressCall<char> call) {
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
        opened(handle).progress = call;
    }
}

void __stdcall SetProcessDataProcW(HANDLE handle, wcx::ProgressCall<wchar_t> call) {
    if (handle != nullptr && handle != INVALID_HANDLE_VALUE) {
        opened(handle).progressWide = call;
    }
}

int __stdcall GetPackerCaps() {
    return wcx::kCapMultiple | wcx::kCapByContent | wcx::kCapSearchText;
}

BOOL __stdcall CanYouHandleThisFile(char* name) {
    return canHandle(name);
}

BOOL __stdcall CanYouHandleThisFileW(wchar_t* name) {
    return canHandle(name);
}

} // extern "C"
