#pragma once

#include "mm6r/rules/clock.h"

#include <cstdint>

namespace mm6r::game {

// The game's time (08-gameplay-systems.md), counted as the saves of the
// original count it: kTicksPerMinute to a game minute from midnight of
// 1 January of the first year.
class GameClock {
public:
    static constexpr std::uint64_t kTicksPerMinute = 256;
    static constexpr std::uint64_t kMinutesPerDay = 24 * 60;

    // A clock at midnight of the first day; `pace` from the rules (a pace of
    // 0 stops it).
    explicit GameClock(const rules::Clock& pace = {}) : m_pace(pace) {}

    [[nodiscard]] std::uint64_t ticks() const noexcept { return m_ticks; }
    // Its pace and calendar.
    [[nodiscard]] const rules::Clock& pace() const noexcept { return m_pace; }
    void setTicks(std::uint64_t ticks) noexcept;
    // Sets the clock to `hour` (0..24, fractions allowed) of day `day` (0: the first).
    void setTime(std::uint64_t day, float hour) noexcept;

    // Moves the clock on by `realSeconds` at its pace; fractions of a tick
    // are kept for the next call.
    void advance(float realSeconds) noexcept;

    // Whole days since the first; the hour of the day, 0 to below 24.
    [[nodiscard]] std::uint64_t day() const noexcept;
    [[nodiscard]] float hour() const noexcept;

    // The date by the calendar of the rules (with no calendar, all 0).
    struct Date {
        int year = 0;
        int month = 0;   // 0: the first
        int day = 0;     // of the month, 1: the first
        int weekday = 0; // 0 Sunday .. 6 Saturday
        int hour = 0;    // 0..23
        int minute = 0;  // 0..59
        int second = 0;  // 0..59
    };
    [[nodiscard]] Date date() const noexcept;

private:
    rules::Clock m_pace;
    std::uint64_t m_ticks = 0;
    double m_fraction = 0.0; // of a tick, not yet counted
};

} // namespace mm6r::game
