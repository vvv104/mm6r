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

float GameClock::hour() const noexcept {
    const auto ofDay = static_cast<double>(m_ticks % kTicksPerDay) + m_fraction;
    return static_cast<float>(ofDay / static_cast<double>(kTicksPerMinute) / 60.0);
}

} // namespace mm6r::game
