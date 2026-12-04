#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <string>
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

// How the game is shown at the start (ui/display.json, then the player's
// mm6r-display.json beside the program, which the game writes as it
// closes): full screen or in a window, the window maximized or not, and its
// size in the screen's pixels when it is neither.
struct DisplaySettings {
    bool fullscreen = false;
    bool maximized = false;
    IVec2 window{1280, 720};
    // The frame rate and what of a frame takes how long, in the corner (for
    // debugging).
    bool fps = false;
};

// The settings of a JSON object: "fullscreen", "maximized" and "fps" (true or
// false) and "window" (two whole numbers from 1); one left out keeps what
// `base` has.
[[nodiscard]] core::Result<DisplaySettings>
parseDisplaySettings(std::string_view json, std::string_view source, const DisplaySettings& base = {});

// `settings` as the JSON object parseDisplaySettings reads.
[[nodiscard]] std::string displaySettingsJson(const DisplaySettings& settings);

} // namespace mm6r::app
