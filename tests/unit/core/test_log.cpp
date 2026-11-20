#include "mm6r/core/log.h"

#include <doctest/doctest.h>

using mm6r::core::logger;
using mm6r::core::LogLevel;
using mm6r::core::setLogLevel;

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
