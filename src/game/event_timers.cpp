#include "mm6r/game/event_timers.h"

#include "mm6r/game/game_clock.h"

namespace mm6r::game {

namespace {

constexpr std::uint64_t kTicksPerDay = GameClock::kTicksPerMinute * GameClock::kMinutesPerDay;
constexpr std::uint64_t kSecondsPerMinute = 60;
constexpr std::uint64_t kDaysPerWeek = 7;

} // namespace

std::optional<std::uint64_t> nextFiring(const data::EvtTimer& timer, std::uint64_t now,
                                        const rules::Clock& calendar) {
    if (timer.interval != 0) {
        return now + (static_cast<std::uint64_t>(timer.interval) * kTicksPerHalfMinute);
    }
    if (timer.hour >= 24 || timer.minute >= 60 || timer.second >= 60) {
        return std::nullopt;
    }
    // The length of its period, the first of which starts with the clock.
    const auto month = static_cast<std::uint64_t>(calendar.daysPerMonth > 0 ? calendar.daysPerMonth : 0);
    const auto year =
        month * static_cast<std::uint64_t>(calendar.monthsPerYear > 0 ? calendar.monthsPerYear : 0);
    std::uint64_t days = 1;
    if (timer.yearly) {
        days = year;
    } else if (timer.monthly) {
        days = month;
    } else if (timer.weekly) {
        days = kDaysPerWeek;
    }
    if (days == 0) {
        return std::nullopt;
    }
    const std::uint64_t period = days * kTicksPerDay;
    const std::uint64_t offset =
        (((static_cast<std::uint64_t>(timer.hour) * 60) + timer.minute) * GameClock::kTicksPerMinute) +
        (static_cast<std::uint64_t>(timer.second) * GameClock::kTicksPerMinute / kSecondsPerMinute);
    const std::uint64_t thisOne = ((now / period) * period) + offset;
    return thisOne > now ? thisOne : thisOne + period;
}

} // namespace mm6r::game
