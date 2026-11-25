#include "mm6r/rules/clock.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <ostream>

using mm6r::rules::loadClock;
using mm6r::rules::parseClock;

TEST_CASE("parseClock reads the pace of the game's clock") {
    const auto clock = parseClock(R"({"clock": {"gameSecondsPerRealSecond": 12.5, "daysPerMonth": 30,
        "monthsPerYear": 10, "firstYear": 900, "firstWeekday": 3}})",
                                  "test.json");
    REQUIRE(clock.ok());
    CHECK(clock.value().gameSecondsPerRealSecond == doctest::Approx(12.5f));
    CHECK(clock.value().daysPerMonth == 30);
    CHECK(clock.value().monthsPerYear == 10);
    CHECK(clock.value().firstYear == 900);
    CHECK(clock.value().firstWeekday == 3);
}

TEST_CASE("parseClock names what is wrong") {
    CHECK(parseClock("{", "a.json").error().context == "a.json");
    CHECK(parseClock(R"({"travel": {}})", "b.json").error().context == "b.json: clock");
    CHECK(parseClock(R"({"clock": {}})", "c.json").error().context ==
          "c.json: clock.gameSecondsPerRealSecond");
    CHECK(parseClock(R"({"clock": {"gameSecondsPerRealSecond": 0}})", "d.json").error().context ==
          "d.json: clock.gameSecondsPerRealSecond");
    CHECK(parseClock(R"({"clock": {"gameSecondsPerRealSecond": 30, "daysPerMonth": 28, "monthsPerYear": 12,
        "firstYear": 1165, "firstWeekday": 7}})",
                     "e.json")
              .error()
              .context == "e.json: clock.firstWeekday");
    CHECK(parseClock(R"({"clock": {"gameSecondsPerRealSecond": 30}})", "f.json").error().context ==
          "f.json: clock.daysPerMonth");
    CHECK_FALSE(loadClock("no/such/rules.json").ok());
}

TEST_CASE("parseClock reads the moon's phases by the day of the month") {
    const auto clock = parseClock(R"({"clock": {"gameSecondsPerRealSecond": 30, "daysPerMonth": 28,
        "monthsPerYear": 12, "firstYear": 1165, "firstWeekday": 1,
        "moon": [{"from": 1, "text": 150, "picture": "MOON_NEW"}, {"from": 4, "text": 171, "picture": "MOON_4"}]}})",
                                  "moon.json");
    REQUIRE(clock.ok());
    REQUIRE(mm6r::rules::moonOn(clock.value(), 3) != nullptr);
    CHECK(mm6r::rules::moonOn(clock.value(), 3)->picture == "MOON_NEW");
    CHECK(mm6r::rules::moonOn(clock.value(), 4)->text == 171);
    CHECK(mm6r::rules::moonOn(clock.value(), 28)->picture == "MOON_4");
    CHECK_FALSE(parseClock(R"({"clock": {"gameSecondsPerRealSecond": 30, "daysPerMonth": 28,
        "monthsPerYear": 12, "firstYear": 1165, "firstWeekday": 1,
        "moon": [{"from": 2, "text": 150, "picture": "MOON_NEW"}]}})",
                           "late.json")
                    .ok());
}

TEST_CASE("rules/mm6.json has the measured pace of the clock") {
    const auto clock = loadClock(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(clock.ok());
    CHECK(clock.value().gameSecondsPerRealSecond == doctest::Approx(30.0f));
    CHECK(clock.value().daysPerMonth == 28);
    CHECK(clock.value().firstWeekday == 1); // 1 January 1165 is a Monday
    // Measured in the original's Time in Enroth: by the day of the month.
    const auto& measured = clock.value();
    CHECK(mm6r::rules::moonOn(measured, 1)->picture == "MOON_NEW");
    CHECK(mm6r::rules::moonOn(measured, 7)->picture == "MOON_4");
    CHECK(mm6r::rules::moonOn(measured, 10)->picture == "MOON_2");
    CHECK(mm6r::rules::moonOn(measured, 14)->picture == "MOON_3");
    CHECK(mm6r::rules::moonOn(measured, 17)->picture == "MOON_FUL");
    CHECK(mm6r::rules::moonOn(measured, 21)->picture == "MOON_3");
    CHECK(mm6r::rules::moonOn(measured, 24)->picture == "MOON_2");
    CHECK(mm6r::rules::moonOn(measured, 28)->picture == "MOON_4");
    // Night to 5, Dawn the hour of 5, Day from 6, Dusk the hour of 20, Night from 21.
    CHECK(mm6r::rules::dayPartAt(measured, 4)->text == 567);
    CHECK(mm6r::rules::dayPartAt(measured, 5)->text == 55);
    CHECK(mm6r::rules::dayPartAt(measured, 6)->text == 56);
    CHECK(mm6r::rules::dayPartAt(measured, 19)->text == 56);
    CHECK(mm6r::rules::dayPartAt(measured, 20)->text == 566);
    CHECK(mm6r::rules::dayPartAt(measured, 23)->text == 567);
}
