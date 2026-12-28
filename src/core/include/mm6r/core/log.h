#pragma once

#include <spdlog/logger.h>

#include <cstddef>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::core {

enum class LogLevel { Trace, Debug, Info, Warning, Error, Off };

// Sets the level of every existing and future category logger. Loggers write
// to stderr and keep their last lines in memory (recentLogLines); a file is
// added by startLogFile.
void setLogLevel(LogLevel level);

// Logger of a category ("data", "game.evt", "render"...). The same category
// always returns the same logger.
[[nodiscard]] std::shared_ptr<spdlog::logger> logger(std::string_view category);

// How many of the last lines of every logger are kept in memory.
inline constexpr std::size_t kRecentLogLines = 200;

// The last lines written by any logger, oldest first, each as written.
[[nodiscard]] std::vector<std::string> recentLogLines();

// Every logger writes into `file` too from now on, each line at once (a
// crash loses nothing). The file of the run before, if there, becomes
// `previous` first. False when the file cannot be made.
[[nodiscard]] bool startLogFile(const std::filesystem::path& file, const std::filesystem::path& previous);

// Stops writing into the file of startLogFile (the file is closed).
void stopLogFile();

} // namespace mm6r::core
