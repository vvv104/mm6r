#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace mm6r::platform {

// What a crash leaves (11-coding-standards.md): a text report in the folder
// of mm6r's own files, mm6r-crash-<date>_<time>.txt (core/crash_report.h),
// the last kKeptCrashReports kept, and a window saying where it is, or
// holding its text when it could not be written.

// The window's words, from lang/ (the program's own strings are never
// written in the code): its title, and the text with %s for the report's
// path, or for the report itself when it could not be written.
struct CrashWords {
    std::string title;
    std::string saved;
    std::string unsaved;
};

// Catches crashes from now on: an exception of the system no code handles
// (Windows), std::terminate, abort and the signals of a fault. The report
// goes into `folder`; none is written with an empty folder.
void catchCrashes(const std::filesystem::path& folder, CrashWords words);

// A note the report gives (the graphics, the map, where the party is): set
// as it changes; a note of the same key is replaced. Kept in fixed room, so
// that a crash reads it without asking for memory; a long one is cut.
void setCrashNote(std::string_view key, std::string_view value);

// Ends the program as a crash with the report saying `what`: for a fatal
// error found by the program itself (a shader that does not compile).
[[noreturn]] void crashWith(std::string_view what);

// The system as the log and crash reports name it: Windows 10.0.26300, or
// the platform's name elsewhere.
[[nodiscard]] std::string systemText();

// The console: with `own`, a window of its own (--console); else the one
// the program was started from, if any, so that a start from a terminal
// shows the log there. The program itself opens none (Windows: no console
// window on a double click).
void attachConsole(bool own);

} // namespace mm6r::platform
