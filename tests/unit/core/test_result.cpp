#include "mm6r/core/result.h"

#include <doctest/doctest.h>

#include <memory>
#include <string>

using mm6r::core::Error;
using mm6r::core::makeError;
using mm6r::core::Result;

namespace {

Result<int> parsePositive(int value) {
    if (value <= 0) {
        return makeError("not positive", "value=" + std::to_string(value));
    }
    return value;
}

Result<void> check(bool good) {
    if (!good) {
        return makeError("check failed");
    }
    return {};
}

} // namespace

TEST_CASE("Result holds a value") {
    const Result<int> result = parsePositive(5);
    CHECK(result.ok());
    CHECK(static_cast<bool>(result));
    CHECK(result.value() == 5);
}

TEST_CASE("Result holds an error with context") {
    const Result<int> result = parsePositive(-1);
    REQUIRE_FALSE(result.ok());
    CHECK(result.error().message == "not positive");
    CHECK(result.error().context == "value=-1");
}

TEST_CASE("Result moves out a move-only value") {
    Result<std::unique_ptr<int>> result = std::make_unique<int>(7);
    REQUIRE(result.ok());
    const std::unique_ptr<int> owned = std::move(result).value();
    CHECK(*owned == 7);
}

TEST_CASE("Result<void> reports success and failure") {
    CHECK(check(true).ok());
    const Result<void> failed = check(false);
    REQUIRE_FALSE(failed.ok());
    CHECK(failed.error().message == "check failed");
    CHECK(failed.error().context.empty());
}
