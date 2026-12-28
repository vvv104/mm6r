#pragma once

#include "mm6r/render/gpu_times.h"

#include <string>

namespace mm6r::app {

// What one frame took, in seconds: the whole of it, and of it the game's
// update (of it the world's steps, `stepCount` of them), its drawing and
// the frame's presenting (which waits for the graphics card); and what the
// graphics card measured of a frame, with its draw calls (none: not shown).
struct FrameTimes {
    double total = 0.0;
    double update = 0.0;
    double steps = 0.0;
    int stepCount = 0;
    double draw = 0.0;
    double present = 0.0;
    render::GpuTimes gpu{};
};

// The frame rate shown for debugging (`fps` of the display settings): the
// frames are counted over `span` seconds at a time, and a line of their rate,
// their mean and longest length and the mean of each part is made of them.
class FrameMeter {
public:
    explicit FrameMeter(double span = 0.5) : m_span(span) {}

    // Counts a frame; true once a new line is made of the frames so far.
    bool add(const FrameTimes& frame);
    // The last line made: empty until the first span is over.
    [[nodiscard]] const std::string& line() const noexcept { return m_line; }
    // The frame rate of the last line (0 until the first span is over).
    [[nodiscard]] double rate() const noexcept { return m_rate; }

private:
    double m_span;
    int m_frames = 0;
    FrameTimes m_sum;
    unsigned long long m_draws = 0;
    double m_longest = 0.0;
    double m_rate = 0.0;
    std::string m_line;
};

} // namespace mm6r::app
