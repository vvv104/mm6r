#pragma once

#include <spdlog/logger.h>

#include <memory>
#include <string_view>

namespace mm6r::core {

enum class LogLevel { Trace, Debug, Info, Warning, Error, Off };

// Sets the level of every existing and future category logger. Loggers write
// to stderr until other sinks are configured.
void setLogLevel(LogLevel level);

// Logger of a category ("data", "game.evt", "render"...). The same category
// always returns the same logger.
[[nodiscard]] std::shared_ptr<spdlog::logger> logger(std::string_view category);

} // namespace mm6r::core
