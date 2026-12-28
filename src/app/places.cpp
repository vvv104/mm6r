#include "mm6r/app/places.h"

#include "mm6r/platform/window.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

namespace mm6r::app {

namespace {

// The entry of `dir` named `name` in any case (the game's folders differ:
// DATA, Data, data).
std::optional<std::filesystem::path> childNamed(const std::filesystem::path& dir, std::string_view name) {
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(dir, error)) {
        const auto found = entry.path().filename().string();
        if (found.size() == name.size() &&
            std::equal(found.begin(), found.end(), name.begin(), [](char a, char b) {
                return std::tolower(static_cast<unsigned char>(a)) ==
                       std::tolower(static_cast<unsigned char>(b));
            })) {
            return entry.path();
        }
    }
    return std::nullopt;
}

} // namespace

OwnFiles ownFilesFor(const std::filesystem::path& programDir, const std::filesystem::path& sourceTree) {
    const auto shipped = programDir / "mm6r";
    std::error_code error;
    if (std::filesystem::is_regular_file(shipped / "rules" / "mm6.json", error)) {
        return {
            .rules = shipped / "rules", .ui = shipped / "ui", .lang = shipped / "lang", .written = shipped};
    }
    return {.rules = sourceTree / "rules",
            .ui = sourceTree / "ui",
            .lang = sourceTree / "lang",
            .written = programDir};
}

std::optional<std::filesystem::path> sourceTreeAbove(const std::filesystem::path& programDir) {
    std::error_code error;
    for (auto dir = programDir; !dir.empty(); dir = dir.parent_path()) {
        if (std::filesystem::is_regular_file(dir / "rules" / "mm6.json", error)) {
            return dir;
        }
        if (dir == dir.parent_path()) {
            break;
        }
    }
    return std::nullopt;
}

const OwnFiles& ownFiles() {
    static const OwnFiles files = [] {
        const auto programDir = platform::programDirectory();
        return ownFilesFor(programDir, sourceTreeAbove(programDir).value_or(programDir));
    }();
    return files;
}

bool holdsGame(const std::filesystem::path& dir) {
    const auto data = childNamed(dir, "data");
    return data && childNamed(*data, "icons.lod").has_value();
}

bool canWriteInto(const std::filesystem::path& dir) {
    const auto probe = dir / "mm6r-write-probe.tmp";
    bool made = false;
    {
        std::ofstream out(probe, std::ios::binary | std::ios::trunc);
        out << "mm6r";
        out.close();
        made = !out.fail();
    }
    std::error_code ignored;
    std::filesystem::remove(probe, ignored);
    return made;
}

std::filesystem::path localAppData() {
#if defined(_WIN32)
    wchar_t* buffer = nullptr;
    std::size_t length = 0;
    std::filesystem::path found;
    if (_wdupenv_s(&buffer, &length, L"LOCALAPPDATA") == 0 && buffer != nullptr) {
        found = buffer;
    }
    std::free(buffer);
    return found;
#else
    return {};
#endif
}

std::filesystem::path virtualStoreFor(const std::filesystem::path& dir,
                                      const std::filesystem::path& localAppData) {
    return localAppData / "VirtualStore" / dir.relative_path();
}

std::filesystem::path SharedFolder::read(const std::filesystem::path& name) const {
    std::error_code error;
    const auto own = written / name;
    if (!under || std::filesystem::exists(own, error)) {
        return own;
    }
    const auto below = *under / name;
    return std::filesystem::exists(below, error) ? below : own;
}

SharedFolder sharedFolder(const std::filesystem::path& dir, bool writable,
                          const std::filesystem::path& localAppData) {
    if (writable || localAppData.empty()) {
        return {.written = dir, .under = std::nullopt};
    }
    return {.written = virtualStoreFor(dir, localAppData), .under = dir};
}

std::filesystem::path ownWrittenFolder(const std::filesystem::path& preferred, bool writable,
                                       const std::filesystem::path& localAppData) {
    if (writable) {
        return preferred;
    }
    return localAppData.empty() ? std::filesystem::path() : localAppData / "mm6r";
}

std::filesystem::path settingsFile(const std::filesystem::path& programDir, const OwnFiles& own) {
    if (holdsGame(programDir)) {
        return childNamed(programDir, "mm6.ini").value_or(programDir / "mm6.ini");
    }
    return own.written / "mm6r.ini";
}

std::optional<std::filesystem::path> gameFolder(const std::optional<std::filesystem::path>& argument,
                                                const std::optional<std::filesystem::path>& variable,
                                                const std::filesystem::path& programDir) {
    // Without a separator at the end (C:/Games/MM6/ as C:/Games/MM6).
    const auto bare = [](const std::filesystem::path& dir) {
        return dir.has_filename() || dir == dir.root_path() ? dir : dir.parent_path();
    };
    if (argument) {
        return bare(*argument);
    }
    if (variable) {
        return bare(*variable);
    }
    if (holdsGame(programDir)) {
        return programDir;
    }
    return std::nullopt;
}

} // namespace mm6r::app
