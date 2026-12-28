#include "mm6r/core/log.h"

#include <spdlog/sinks/base_sink.h>
#include <spdlog/sinks/dist_sink.h>
#include <spdlog/sinks/ringbuffer_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include <fstream>
#include <mutex>
#include <string>
#include <system_error>

namespace mm6r::core {

namespace {

// The lines of the file and of memory: as on the console, without colours.
constexpr const char* kPattern = "[%Y-%m-%d %H:%M:%S.%e] [%n] [%l] %v";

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

// The log file. The path is the system's own (wide on Windows), so that a
// folder with letters beyond ASCII in its name opens as well.
class FileSink final : public spdlog::sinks::base_sink<std::mutex> {
public:
    explicit FileSink(const std::filesystem::path& file) : m_out(file, std::ios::binary | std::ios::trunc) {}
    [[nodiscard]] bool opened() const { return m_out.is_open(); }

protected:
    void sink_it_(const spdlog::details::log_msg& message) override {
        spdlog::memory_buf_t line;
        formatter_->format(message, line);
        m_out.write(line.data(), static_cast<std::streamsize>(line.size()));
    }
    void flush_() override { m_out.flush(); }

private:
    std::ofstream m_out;
};

std::mutex& creationMutex() {
    static std::mutex mutex;
    return mutex;
}

// Where every logger writes: stderr, the last lines in memory and, once
// started, the file.
struct Sinks {
    std::shared_ptr<spdlog::sinks::dist_sink_mt> all = std::make_shared<spdlog::sinks::dist_sink_mt>();
    std::shared_ptr<spdlog::sinks::ringbuffer_sink_mt> recent =
        std::make_shared<spdlog::sinks::ringbuffer_sink_mt>(kRecentLogLines);
    std::shared_ptr<FileSink> file;

    Sinks() {
        recent->set_pattern(kPattern);
        all->add_sink(std::make_shared<spdlog::sinks::stderr_color_sink_mt>());
        all->add_sink(recent);
    }
};

Sinks& sinks() {
    static Sinks instance;
    return instance;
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
    auto made = std::make_shared<spdlog::logger>(name, sinks().all);
    spdlog::initialize_logger(made);
    // Each line written out at once: a crash loses none of the file (after
    // the registry, which sets its own).
    made->flush_on(spdlog::level::trace);
    return made;
}

std::vector<std::string> recentLogLines() {
    return sinks().recent->last_formatted();
}

bool startLogFile(const std::filesystem::path& file, const std::filesystem::path& previous) {
    stopLogFile();
    std::error_code error;
    if (std::filesystem::exists(file, error)) {
        std::filesystem::remove(previous, error);
        std::filesystem::rename(file, previous, error);
    }
    auto made = std::make_shared<FileSink>(file);
    if (!made->opened()) {
        return false;
    }
    made->set_pattern(kPattern);
    sinks().file = made;
    sinks().all->add_sink(made);
    return true;
}

void stopLogFile() {
    auto& own = sinks();
    if (own.file) {
        own.all->remove_sink(own.file);
        own.file.reset();
    }
}

} // namespace mm6r::core
