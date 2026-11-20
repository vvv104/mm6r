#include "mm6r/core/log.h"

#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <mutex>
#include <string>

namespace mm6r::core {

namespace {

spdlog::level::level_enum toSpdlog(LogLevel level) {
    switch (level) {
    case LogLevel::Trace:
        return spdlog::level::trace;
    case LogLevel::Debug:
        return spdlog::level::debug;
    case LogLevel::Info:
        return spdlog::level::info;
    case LogLevel::Warning:
        return spdlog::level::warn;
    case LogLevel::Error:
        return spdlog::level::err;
    case LogLevel::Off:
        return spdlog::level::off;
    }
    return spdlog::level::info;
}

std::mutex& creationMutex() {
    static std::mutex mutex;
    return mutex;
}

} // namespace

void setLogLevel(LogLevel level) {
    // Applies to registered loggers and becomes the level of new ones.
    spdlog::set_level(toSpdlog(level));
}

std::shared_ptr<spdlog::logger> logger(std::string_view category) {
    const std::string name(category);
    const std::scoped_lock lock(creationMutex());
    if (auto existing = spdlog::get(name)) {
        return existing;
    }
    return spdlog::stderr_color_mt(name);
}

} // namespace mm6r::core
