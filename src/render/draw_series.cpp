#include "draw_series.h"

#include "mm6r/core/types.h"

#include <limits>

namespace mm6r::render {

void submit(bgfx::ViewId view, bgfx::ProgramHandle program) {
    // A draw with a scissor, the whole view, between draws without one ends
    // the series before it and after it.
    constexpr u32 kSeries = 64;
    static u32 drawn = 0;
    if (++drawn % kSeries == 0) {
        constexpr u16 kWhole = std::numeric_limits<u16>::max();
        bgfx::setScissor(0, 0, kWhole, kWhole);
    }
    bgfx::submit(view, program);
}

} // namespace mm6r::render
