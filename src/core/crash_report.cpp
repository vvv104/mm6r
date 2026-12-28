#include "mm6r/core/crash_report.h"

#include <algorithm>
#include <format>
#include <string_view>
#include <system_error>

namespace mm6r::core {

namespace {

constexpr std::string_view kPrefix = "mm6r-crash-";
constexpr std::string_view kSuffix = ".txt";

} // namespace

std::string crashFileName(const std::tm& local) {
    return std::format("{}{:04}-{:02}-{:02}_{:02}-{:02}-{:02}{}", kPrefix, local.tm_year + 1900,
                       local.tm_mon + 1, local.tm_mday, local.tm_hour, local.tm_min, local.tm_sec, kSuffix);
}

std::vector<std::filesystem::path> crashReportsToRemove(const std::filesystem::path& folder,
                                                        std::size_t kept) {
    std::vector<std::filesystem::path> reports;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        const auto name = entry.path().filename().string();
        // The name's date and time sort as the crashes came.
        constexpr std::size_t kStamp = 19; // 2026-12-28_14-05-07
        if (name.size() == kPrefix.size() + kStamp + kSuffix.size() && name.starts_with(kPrefix) &&
            name.ends_with(kSuffix)) {
            reports.push_back(entry.path());
        }
    }
    const std::size_t room = kept > 0 ? kept - 1 : 0; // the new one is the last kept
    if (reports.size() <= room) {
        return {};
    }
    std::ranges::sort(reports, [](const auto& a, const auto& b) { return a.filename() < b.filename(); });
    reports.resize(reports.size() - room);
    return reports;
}

std::string crashReportText(const CrashReport& report) {
    std::string text = "mm6r crash report\n\n";
    text += report.what + "\n\n";
    text += std::format("version: {}\n", report.version);
    text += std::format("time: {} (UTC {})\n\n", report.localTime, report.utcTime);
    text += "stack:\n";
    for (const auto& frame : report.stack) {
        text += std::format("  {}\n", frame);
    }
    text += "\n";
    for (const auto& [key, value] : report.notes) {
        text += std::format("{}: {}\n", key, value);
    }
    text += "\nthe last lines of the log:\n";
    for (const auto& line : report.recentLines) {
        text += line;
        if (!line.ends_with('\n')) {
            text += '\n';
        }
    }
    return text;
}

} // namespace mm6r::core
