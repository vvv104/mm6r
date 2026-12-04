#include "mm6r/app/frame_meter.h"

#include <algorithm>
#include <cmath>
#include <format>

namespace mm6r::app {

bool FrameMeter::add(const FrameTimes& frame) {
    ++m_frames;
    m_sum.total += frame.total;
    m_sum.update += frame.update;
    m_sum.steps += frame.steps;
    m_sum.stepCount += frame.stepCount;
    m_sum.draw += frame.draw;
    m_sum.present += frame.present;
    m_longest = std::max(m_longest, frame.total);
    if (m_sum.total < m_span) {
        return false;
    }
    constexpr double kMilliseconds = 1000.0;
    const double frames = m_frames;
    const auto mean = [frames](double sum) { return sum * kMilliseconds / frames; };
    m_rate = frames / m_sum.total;
    m_line =
        std::format("{} fps  frame {:.1f} ms (longest {:.1f})  update {:.1f} (steps {:.1f}: {:.1f} a frame)  "
                    "draw {:.1f}  present {:.1f}",
                    std::lround(m_rate), mean(m_sum.total), m_longest * kMilliseconds, mean(m_sum.update),
                    mean(m_sum.steps), static_cast<double>(m_sum.stepCount) / frames, mean(m_sum.draw),
                    mean(m_sum.present));
    m_frames = 0;
    m_sum = {};
    m_longest = 0.0;
    return true;
}

} // namespace mm6r::app
