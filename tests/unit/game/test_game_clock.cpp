#include "mm6r/game/game_clock.h"

#include <doctest/doctest.h>

#include <ostream>

using mm6r::game::GameClock;

namespace {

// A clock that runs at the original's pace, nothing else of a calendar.
mm6r::rules::Clock runningClock() {
    mm6r::rules::Clock clock;
    clock.gameSecondsPerRealSecond = 30.0f;
    return clock;
}

} // namespace

TEST_CASE("GameClock counts 256 ticks to a game minute from midnight of the first day") {
    GameClock clock;
    CHECK(clock.ticks() == 0);
    clock.setTime(1, 21.5f); // 2 January, 21:30
    CHECK(clock.ticks() == ((24 * 60) + (21 * 60) + 30) * 256);
    CHECK(clock.day() == 1);
    CHECK(clock.hour() == doctest::Approx(21.5f));
    clock.setTicks(138240); // a new game of the original starts at 9:00
    CHECK(clock.day() == 0);
    CHECK(clock.hour() == doctest::Approx(9.0f));
}

TEST_CASE("GameClock runs at its pace and keeps fractions of a tick") {
    GameClock clock(runningClock());
    clock.setTime(0, 9.0f);
    const auto start = clock.ticks();
    clock.advance(2.0f); // one game minute
    CHECK(clock.ticks() - start == 256);
    for (int i = 0; i < 60; ++i) {
        clock.advance(1.0f / 60.0f); // 128 ticks a real second: 2.133 a step
    }
    CHECK(clock.ticks() - start == 256 + 128);

    GameClock stopped;
    stopped.advance(100.0f);
    CHECK(stopped.ticks() == 0);
}

TEST_CASE("GameClock goes into the next day") {
    GameClock clock(runningClock());
    clock.setTime(0, 23.9f);
    clock.advance(20.0f); // ten game minutes
    CHECK(clock.day() == 1);
    CHECK(clock.hour() == doctest::Approx(0.0667f).epsilon(0.01));
}

TEST_CASE("GameClock tells the date by the calendar") {
    const mm6r::rules::Clock rules{.gameSecondsPerRealSecond = 30.0f,
                                   .daysPerMonth = 28,
                                   .monthsPerYear = 12,
                                   .firstYear = 1165,
                                   .firstWeekday = 1,
                                   .moon = {},
                                   .dayParts = {}};
    GameClock clock(rules);
    clock.setTime(1, 21.0f + (33.0f / 60.0f)); // 2 January 1165, 21:33, a Tuesday
    auto date = clock.date();
    CHECK(date.year == 1165);
    CHECK(date.month == 0);
    CHECK(date.day == 2);
    CHECK(date.weekday == 2);
    CHECK(date.hour == 21);
    CHECK(date.minute == 33);
    clock.setTime((28 * 12) + 28 + 6, 0.0f); // 7 February 1166
    date = clock.date();
    CHECK(date.year == 1166);
    CHECK(date.month == 1);
    CHECK(date.day == 7);
    CHECK(date.weekday == 0); // 28-day months keep the weekdays: the 7th is a Sunday
}
