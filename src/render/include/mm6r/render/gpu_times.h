#pragma once

#include "mm6r/core/types.h"

#include <span>

namespace mm6r::render {

// One view's time on the graphics card, in seconds.
struct ViewTime {
    u16 view = 0;
    double seconds = 0.0;
};

// What a frame took of the graphics card, in seconds, by the kinds of its
// views (src/render/views.h): the depth seen from the sun or the moon, that
// round our fires, the world mirrored under the water, the world itself (the
// sky, the faces), its sprites and monsters, its flames (torches), their
// smoke, the fire balls and their bursts, and what is drawn over it (the scene's picture copied, the
// interface, the debug UI, the black bars); and its draw calls.
struct GpuTimes {
    u32 draws = 0;
    double total = 0.0;
    double sunShadows = 0.0;
    double fireShadows = 0.0;
    double reflection = 0.0;
    double world = 0.0;
    double sprites = 0.0;
    double flames = 0.0;
    double smoke = 0.0;
    double balls = 0.0;
    double overlay = 0.0;
};

// `views` summed by their kinds; `draws` and `total` as given. A view of none
// of them (none past the black bars) is left out.
[[nodiscard]] GpuTimes groupViews(std::span<const ViewTime> views, u32 draws, double total);

} // namespace mm6r::render
