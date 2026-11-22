#include "mm6r/game/fixed_step.h"

#include <glm/common.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mm6r::game {

FixedStep::FixedStep(int hz, int maxSteps)
    : m_step(1.0 / static_cast<double>(std::max(hz, 1))), m_maxSteps(std::max(maxSteps, 1)) {}

int FixedStep::advance(double seconds) {
    m_left += std::max(seconds, 0.0);
    // A hair of rounding must not lose a step that is due.
    constexpr double kSlack = 1e-9;
    const auto due = static_cast<int>(std::floor((m_left / m_step) + kSlack));
    if (due > m_maxSteps) {
        m_left = std::fmod(m_left, m_step);
        return m_maxSteps;
    }
    m_left = std::max(m_left - (due * m_step), 0.0);
    return due;
}

Placement interpolate(const Placement& from, const Placement& to, float alpha) {
    constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;
    const float turn = std::remainder(to.yaw - from.yaw, kTurn);
    return {.position = glm::mix(from.position, to.position, alpha), .yaw = from.yaw + (turn * alpha)};
}

} // namespace mm6r::game
