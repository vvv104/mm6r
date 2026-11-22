#include "mm6r/rules/clock.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <ostream>

using mm6r::rules::loadClock;
using mm6r::rules::parseClock;

TEST_CASE("parseClock reads the pace of the game's clock") {
    const auto clock = parseClock(R"({"clock": {"gameSecondsPerRealSecond": 12.5}})", "test.json");
    REQUIRE(clock.ok());
    CHECK(clock.value().gameSecondsPerRealSecond == doctest::Approx(12.5f));
}

TEST_CASE("parseClock names what is wrong") {
    CHECK(parseClock("{", "a.json").error().context == "a.json");
    CHECK(parseClock(R"({"travel": {}})", "b.json").error().context == "b.json: clock");
    CHECK(parseClock(R"({"clock": {}})", "c.json").error().context ==
          "c.json: clock.gameSecondsPerRealSecond");
    CHECK(parseClock(R"({"clock": {"gameSecondsPerRealSecond": 0}})", "d.json").error().context ==
          "d.json: clock.gameSecondsPerRealSecond");
    CHECK_FALSE(loadClock("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json has the measured pace of the clock") {
    const auto clock = loadClock(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(clock.ok());
    CHECK(clock.value().gameSecondsPerRealSecond == doctest::Approx(30.0f));
}
