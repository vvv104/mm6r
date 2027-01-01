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
    m_draws += frame.gpu.draws;
    m_sum.gpu.total += frame.gpu.total;
    m_sum.gpu.sunShadows += frame.gpu.sunShadows;
    m_sum.gpu.fireShadows += frame.gpu.fireShadows;
    m_sum.gpu.reflection += frame.gpu.reflection;
    m_sum.gpu.world += frame.gpu.world;
    m_sum.gpu.sprites += frame.gpu.sprites;
    m_sum.gpu.flames += frame.gpu.flames;
    m_sum.gpu.smoke += frame.gpu.smoke;
    m_sum.gpu.balls += frame.gpu.balls;
    m_sum.gpu.overlay += frame.gpu.overlay;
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
    if (m_draws > 0) {
        const auto& gpu = m_sum.gpu;
        m_line += std::format(
            "  draws {}  gpu {:.1f} (sun {:.1f}, fires {:.1f}, mirror {:.1f}, world {:.1f}, "
            "sprites {:.1f}, flames {:.1f}, smoke {:.1f}, balls {:.1f}, over {:.1f})",
            std::llround(static_cast<double>(m_draws) / frames), mean(gpu.total), mean(gpu.sunShadows),
            mean(gpu.fireShadows), mean(gpu.reflection), mean(gpu.world), mean(gpu.sprites), mean(gpu.flames),
            mean(gpu.smoke), mean(gpu.balls), mean(gpu.overlay));
    }
    m_frames = 0;
    m_draws = 0;
    m_sum = {};
    m_longest = 0.0;
    return true;
}

} // namespace mm6r::app
