#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <string>
#include <string_view>

namespace mm6r::app {

// The proportions the game is drawn in (06-ui-overlay.md): from 4:3 (the
// original's, its pictures filling the screen) to 12:5 (beyond every 21:9 monitor, 2560x1080 and
// 3440x1440). Within them no element of the screen runs into another; a
// window is kept within them and a screen outside them gets black bars.
inline constexpr float kMinAspect = 4.0f / 3.0f;
inline constexpr float kMaxAspect = 12.0f / 5.0f;

// Where the game is drawn in a window of `window` pixels: all of it within
// the proportions, else the largest part of them in its middle.
struct GameRect {
    IVec2 origin{0};
    IVec2 size{0};
};
[[nodiscard]] GameRect fitAspect(IVec2 window);

// The scale of a window of the original's units on a screen of `screen`
// pixels: the screen's height over the original's 480, less when the
// window's `width` (units) would not go into the screen's width, so that a
// window wider than the original's 640 is all seen down to 4:3.
[[nodiscard]] float fitScale(Vec2 screen, float width);

// How the game is shown at the start (the [mm6r] section of mm6.ini, which
// the game writes as it closes; settings.h): full screen or in a window, the
// window maximized or not, and its size in the screen's pixels when it is
// neither.
struct DisplaySettings {
    bool fullscreen = false;
    bool maximized = false;
    IVec2 window{1280, 720};
};

} // namespace mm6r::app
