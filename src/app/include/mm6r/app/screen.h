#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <string_view>

namespace mm6r::app {

// The proportions the game is drawn in (06-ui-overlay.md): from 3:2 (the
// narrowest laptops) to 12:5 (beyond every 21:9 monitor, 2560x1080 and
// 3440x1440). Within them no element of the screen runs into another; a
// window is kept within them and a screen outside them gets black bars.
inline constexpr float kMinAspect = 3.0f / 2.0f;
inline constexpr float kMaxAspect = 12.0f / 5.0f;

// Where the game is drawn in a window of `window` pixels: all of it within
// the proportions, else the largest part of them in its middle.
struct GameRect {
    IVec2 origin{0};
    IVec2 size{0};
};
[[nodiscard]] GameRect fitAspect(IVec2 window);

// How the game is shown at the start (ui/display.json): full screen or in a
// window, and the window's size in the screen's pixels.
struct DisplaySettings {
    bool fullscreen = false;
    IVec2 window{1280, 720};
};

// The settings of a JSON object: "fullscreen" (true or false) and "window"
// (two whole numbers from 1); one left out keeps its default.
[[nodiscard]] core::Result<DisplaySettings> parseDisplaySettings(std::string_view json,
                                                                 std::string_view source);

} // namespace mm6r::app
