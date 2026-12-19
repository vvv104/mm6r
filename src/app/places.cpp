#include "mm6r/app/places.h"

#include "mm6r/platform/window.h"

#include <algorithm>
#include <cctype>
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

std::filesystem::path settingsFile(const std::filesystem::path& programDir, const OwnFiles& own) {
    if (holdsGame(programDir)) {
        return childNamed(programDir, "mm6.ini").value_or(programDir / "mm6.ini");
    }
    return own.written / "mm6r.ini";
}

std::optional<std::filesystem::path> gameFolder(const std::optional<std::filesystem::path>& argument,
                                                const std::optional<std::filesystem::path>& variable,
                                                const std::filesystem::path& programDir) {
    if (argument) {
        return argument;
    }
    if (variable) {
        return variable;
    }
    if (holdsGame(programDir)) {
        return programDir;
    }
    return std::nullopt;
}

} // namespace mm6r::app
