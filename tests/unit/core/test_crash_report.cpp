#include "mm6r/core/crash_report.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

using mm6r::core::crashFileName;
using mm6r::core::CrashReport;
using mm6r::core::crashReportsToRemove;
using mm6r::core::crashReportText;

TEST_CASE("crash report: named by the date and time of the crash") {
    std::tm when{};
    when.tm_year = 2026 - 1900;
    when.tm_mon = 11;
    when.tm_mday = 28;
    when.tm_hour = 14;
    when.tm_min = 5;
    when.tm_sec = 7;
    CHECK(crashFileName(when) == "mm6r-crash-2026-12-28_14-05-07.txt");
}

TEST_CASE("crash report: the oldest go, so that so many remain with the new one; other files stay") {
    const auto dir = std::filesystem::temp_directory_path() / "mm6r_test_crash_reports";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    for (const char* name : {"mm6r-crash-2026-12-28_10-00-00.txt", "mm6r-crash-2026-12-27_09-00-00.txt",
                             "mm6r-crash-2026-12-28_11-00-00.txt", "mm6r-crash-2026-12-26_23-59-59.txt",
                             "mm6r.log", "mm6r-crash-notes.md"}) {
        std::ofstream(dir / name) << "x";
    }
    auto removed = crashReportsToRemove(dir, 3);
    std::ranges::sort(removed);
    REQUIRE(removed.size() == 2);
    CHECK(removed[0].filename() == "mm6r-crash-2026-12-26_23-59-59.txt");
    CHECK(removed[1].filename() == "mm6r-crash-2026-12-27_09-00-00.txt");
    CHECK(crashReportsToRemove(dir, 10).empty());
    CHECK(crashReportsToRemove(dir / "missing", 3).empty());
    std::filesystem::remove_all(dir);
}

TEST_CASE("crash report: what, the version, when, the stack, the notes and the last lines, in that order") {
    const CrashReport report{
        .what = "EXCEPTION_ACCESS_VIOLATION at mm6r.exe+0x1a2b",
        .version = "0.9.0 (ee2247be, 2026-12-28)",
        .localTime = "2026-12-28 14:05:07",
        .utcTime = "2026-12-28 13:05:07",
        .stack = {"mm6r.exe+0x1a2b", "mm6r.exe+0x0400"},
        .notes = {{"graphics", "Direct3D 12"}, {"map", "oute3.odm"}},
        .recentLines = {"[app] [info] first", "[render] [info] second"},
    };
    const auto text = crashReportText(report);
    const auto at = [&text](const std::string& part) { return text.find(part); };
    REQUIRE(at("mm6r crash report") != std::string::npos);
    REQUIRE(at("EXCEPTION_ACCESS_VIOLATION at mm6r.exe+0x1a2b") != std::string::npos);
    REQUIRE(at("version: 0.9.0 (ee2247be, 2026-12-28)") != std::string::npos);
    REQUIRE(at("time: 2026-12-28 14:05:07 (UTC 2026-12-28 13:05:07)") != std::string::npos);
    REQUIRE(at("  mm6r.exe+0x0400") != std::string::npos);
    REQUIRE(at("graphics: Direct3D 12") != std::string::npos);
    REQUIRE(at("map: oute3.odm") != std::string::npos);
    REQUIRE(at("[render] [info] second") != std::string::npos);
    CHECK(at("mm6r crash report") < at("EXCEPTION_ACCESS_VIOLATION"));
    CHECK(at("version:") < at("  mm6r.exe+0x1a2b"));
    CHECK(at("  mm6r.exe+0x1a2b") < at("  mm6r.exe+0x0400"));
    CHECK(at("  mm6r.exe+0x0400") < at("graphics:"));
    CHECK(at("map:") < at("[app] [info] first"));
    CHECK(at("[app] [info] first") < at("[render] [info] second"));
}
