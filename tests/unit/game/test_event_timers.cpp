#include "mm6r/game/event_timers.h"
#include "mm6r/game/game_clock.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <ostream>

using mm6r::data::EvtTimer;
using mm6r::game::GameClock;
using mm6r::game::kTicksPerHalfMinute;
using mm6r::game::nextFiring;

namespace {

// A calendar of 28-day months and 12-month years, as MM6's.
const mm6r::rules::Clock kCalendar{.gameSecondsPerRealSecond = 30.0f,
                                   .daysPerMonth = 28,
                                   .monthsPerYear = 12,
                                   .firstYear = 1165,
                                   .firstWeekday = 1,
                                   .moon = {},
                                   .dayParts = {}};

constexpr std::uint64_t kMinute = GameClock::kTicksPerMinute;
constexpr std::uint64_t kHour = 60 * kMinute;
constexpr std::uint64_t kDay = GameClock::kTicksPerMinute * GameClock::kMinutesPerDay;

} // namespace

TEST_CASE("nextFiring counts an interval in half-minutes from now") {
    const EvtTimer timer{.interval = 10};
    CHECK(nextFiring(timer, 0, kCalendar) == 10 * kTicksPerHalfMinute);
    CHECK(nextFiring(timer, 1000, kCalendar) == 1000 + (10 * kTicksPerHalfMinute));
    CHECK(kTicksPerHalfMinute * 2 == kMinute);
}

TEST_CASE("nextFiring goes off once a day at its time of day") {
    // At 00:00:01, as the event of New Sorpigal that sets two counters a day.
    const EvtTimer early{.second = 1};
    CHECK(nextFiring(early, 0, kCalendar) == 4);
    CHECK(nextFiring(early, 4, kCalendar) == kDay + 4);
    CHECK(nextFiring(early, 9 * kHour, kCalendar) == kDay + 4);
    // At noon.
    const EvtTimer noon{.hour = 12};
    CHECK(nextFiring(noon, 0, kCalendar) == 12 * kHour);
    CHECK(nextFiring(noon, 13 * kHour, kCalendar) == kDay + (12 * kHour));
}

TEST_CASE("nextFiring goes off at the start of the next week, month or year") {
    const EvtTimer weekly{.weekly = true};
    CHECK(nextFiring(weekly, 0, kCalendar) == 7 * kDay);
    CHECK(nextFiring(weekly, (7 * kDay) + 1, kCalendar) == 14 * kDay);
    const EvtTimer monthly{.monthly = true};
    CHECK(nextFiring(monthly, 0, kCalendar) == 28 * kDay);
    CHECK(nextFiring(monthly, 30 * kDay, kCalendar) == 56 * kDay);
    const EvtTimer yearly{.yearly = true};
    CHECK(nextFiring(yearly, 5 * kDay, kCalendar) == 336 * kDay);
    // At a time of that day.
    const EvtTimer monthlyAtSix{.monthly = true, .hour = 6};
    CHECK(nextFiring(monthlyAtSix, 0, kCalendar) == 6 * kHour);
    CHECK(nextFiring(monthlyAtSix, 6 * kHour, kCalendar) == (28 * kDay) + (6 * kHour));
}

TEST_CASE("nextFiring never fires past the day's end or without a calendar") {
    CHECK_FALSE(nextFiring(EvtTimer{.hour = 24}, 0, kCalendar).has_value());
    CHECK_FALSE(nextFiring(EvtTimer{.minute = 60}, 0, kCalendar).has_value());
    CHECK_FALSE(nextFiring(EvtTimer{.monthly = true}, 0, {}).has_value());
    CHECK_FALSE(nextFiring(EvtTimer{.yearly = true}, 0, {}).has_value());
    // A week and a day need no calendar.
    CHECK(nextFiring(EvtTimer{.weekly = true}, 0, {}) == 7 * kDay);
}
