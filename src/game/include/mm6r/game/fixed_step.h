#pragma once

#include "mm6r/game/world.h"

namespace mm6r::game {

// Steps of the simulation per second (02-architecture.md, "Main loop and time").
inline constexpr int kSimHz = 60;

// Turns the variable time between rendered frames into whole steps of the
// simulation of a fixed length; what is left over carries to the next frame
// and tells how far the frame is between the last two steps.
class FixedStep {
public:
    // `maxSteps` caps the steps of one frame: a frame later than that (a
    // stall, a window being dragged) drops the rest instead of catching up.
    explicit FixedStep(int hz = kSimHz, int maxSteps = kSimHz / 4);

    // Adds `seconds` of real time; returns how many steps to run now.
    int advance(double seconds);

    // The length of one step.
    [[nodiscard]] float seconds() const noexcept { return static_cast<float>(m_step); }

    // How far past the last step the time is, from 0 to 1 of a step.
    [[nodiscard]] float alpha() const noexcept { return static_cast<float>(m_left / m_step); }

private:
    double m_step;
    double m_left = 0.0;
    int m_maxSteps;
};

// The placement `alpha` of the way from `from` to `to`: the position along
// the straight line, the yaw the short way round.
[[nodiscard]] Placement interpolate(const Placement& from, const Placement& to, float alpha);

} // namespace mm6r::game
