#include "mm6r/game/game_clock.h"

#include <cmath>

namespace mm6r::game {

namespace {

constexpr double kSecondsPerMinute = 60.0;
constexpr std::uint64_t kTicksPerDay = GameClock::kTicksPerMinute * GameClock::kMinutesPerDay;

} // namespace

void GameClock::setTicks(std::uint64_t ticks) noexcept {
    m_ticks = ticks;
    m_fraction = 0.0;
}

void GameClock::setTime(std::uint64_t day, float hour) noexcept {
    const double minutes = static_cast<double>(hour) * 60.0;
    setTicks((day * kTicksPerDay) +
             static_cast<std::uint64_t>(std::llround(minutes * static_cast<double>(kTicksPerMinute))));
}

void GameClock::advance(float realSeconds) noexcept {
    if (realSeconds <= 0.0f || m_pace.gameSecondsPerRealSecond <= 0.0f) {
        return;
    }
    m_fraction += static_cast<double>(realSeconds) * static_cast<double>(m_pace.gameSecondsPerRealSecond) *
                  static_cast<double>(kTicksPerMinute) / kSecondsPerMinute;
    const double whole = std::floor(m_fraction);
    m_ticks += static_cast<std::uint64_t>(whole);
    m_fraction -= whole;
}

std::uint64_t GameClock::day() const noexcept {
    return m_ticks / kTicksPerDay;
}

GameClock::Date GameClock::date() const noexcept {
    Date date;
    const auto minutes = m_ticks / kTicksPerMinute;
    date.hour = static_cast<int>((minutes / 60) % 24);
    date.minute = static_cast<int>(minutes % 60);
    date.second = static_cast<int>((m_ticks % kTicksPerMinute) * 60 / kTicksPerMinute);
    if (m_pace.daysPerMonth <= 0 || m_pace.monthsPerYear <= 0) {
        return date;
    }
    const auto days = day();
    const auto perMonth = static_cast<std::uint64_t>(m_pace.daysPerMonth);
    const auto perYear = perMonth * static_cast<std::uint64_t>(m_pace.monthsPerYear);
    date.year = m_pace.firstYear + static_cast<int>(days / perYear);
    date.month = static_cast<int>((days % perYear) / perMonth);
    date.day = static_cast<int>(days % perMonth) + 1;
    date.weekday = static_cast<int>((days + static_cast<std::uint64_t>(m_pace.firstWeekday)) % 7);
    return date;
}

float GameClock::hour() const noexcept {
    const auto ofDay = static_cast<double>(m_ticks % kTicksPerDay) + m_fraction;
    return static_cast<float>(ofDay / static_cast<double>(kTicksPerMinute) / 60.0);
}

} // namespace mm6r::game
