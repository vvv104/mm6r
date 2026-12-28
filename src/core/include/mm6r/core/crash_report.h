#pragma once

#include <cstddef>
#include <ctime>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace mm6r::core {

// The text report a crash leaves for the player to send (11-coding-standards.md).

// How many crash reports are kept, the newest.
inline constexpr std::size_t kKeptCrashReports = 10;

// The report's file for a crash at `local` time: mm6r-crash-2026-12-28_14-52-07.txt.
[[nodiscard]] std::string crashFileName(const std::tm& local);

// The reports in `folder` to remove before one more is written, so that
// `kept` remain with it: the oldest by name beyond the newest kept - 1.
[[nodiscard]] std::vector<std::filesystem::path> crashReportsToRemove(const std::filesystem::path& folder,
                                                                      std::size_t kept);

struct CrashReport {
    std::string what;                                       // the crash: its kind and address
    std::string version;                                    // versionText
    std::string localTime;                                  // when, the player's time
    std::string utcTime;                                    // when, UTC
    std::vector<std::string> stack;                         // module+offset, the innermost first
    std::vector<std::pair<std::string, std::string>> notes; // what the game noted: system, place...
    std::vector<std::string> recentLines;                   // the last lines of the log
};

// The report as the file holds it.
[[nodiscard]] std::string crashReportText(const CrashReport& report);

} // namespace mm6r::core
