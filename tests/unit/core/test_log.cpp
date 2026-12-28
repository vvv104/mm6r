#include "mm6r/core/log.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using mm6r::core::kRecentLogLines;
using mm6r::core::logger;
using mm6r::core::LogLevel;
using mm6r::core::recentLogLines;
using mm6r::core::setLogLevel;
using mm6r::core::startLogFile;
using mm6r::core::stopLogFile;

namespace {

std::string readAll(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

bool contains(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

bool hasLine(std::string_view part) {
    const auto lines = recentLogLines();
    return std::ranges::any_of(lines, [part](const std::string& line) { return contains(line, part); });
}

} // namespace

TEST_CASE("logger returns one instance per category") {
    const auto data = logger("data");
    REQUIRE(data != nullptr);
    CHECK(data->name() == "data");
    CHECK(logger("data") == data);
    CHECK(logger("render") != data);
}

TEST_CASE("setLogLevel applies to existing and new loggers") {
    const auto existing = logger("test.existing");
    setLogLevel(LogLevel::Error);
    CHECK(existing->level() == spdlog::level::err);
    CHECK(logger("test.new")->level() == spdlog::level::err);
    setLogLevel(LogLevel::Info);
    CHECK(existing->level() == spdlog::level::info);
}

TEST_CASE("recentLogLines: the last lines of every category, the newest last, so many at most") {
    logger("test.recent.a")->info("first of the recent");
    logger("test.recent.b")->warn("second of the recent");
    const auto lines = recentLogLines();
    REQUIRE(lines.size() >= 2);
    CHECK(contains(lines[lines.size() - 2], "first of the recent"));
    CHECK(contains(lines[lines.size() - 2], "test.recent.a"));
    CHECK(contains(lines.back(), "second of the recent"));
    for (std::size_t i = 0; i < kRecentLogLines + 10; ++i) {
        logger("test.recent.a")->info("filler {}", i);
    }
    CHECK(recentLogLines().size() == kRecentLogLines);
    CHECK(!hasLine("first of the recent"));
}

TEST_CASE("startLogFile: every category into the file at once; the run before kept") {
    const auto dir = std::filesystem::temp_directory_path() / "mm6r_test_log_file";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto file = dir / "mm6r.log";
    const auto previous = dir / "mm6r.old.log";
    {
        std::ofstream(file, std::ios::binary) << "the run before\n";
    }

    REQUIRE(startLogFile(file, previous));
    logger("test.file")->info("into the file");
    // Read while still open: each line is written at once.
    CHECK(contains(readAll(file), "into the file"));
    CHECK(contains(readAll(file), "test.file"));
    CHECK(readAll(previous) == "the run before\n");
    stopLogFile();

    logger("test.file")->info("after the file");
    CHECK(!contains(readAll(file), "after the file"));
    std::filesystem::remove_all(dir);
}

TEST_CASE("startLogFile: false where no file can be made") {
    const auto dir = std::filesystem::temp_directory_path() / "mm6r_test_log_none" / "missing";
    std::filesystem::remove_all(dir.parent_path());
    CHECK(!startLogFile(dir / "mm6r.log", dir / "mm6r.old.log"));
}
