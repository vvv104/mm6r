#pragma once

#include "mm6r/app/controls.h"
#include "mm6r/app/ini_file.h"
#include "mm6r/app/screen.h"
#include "mm6r/core/result.h"

#include <string_view>

namespace mm6r::app {

// mm6r's own section of mm6.ini; the original reads only its [Settings].
inline constexpr std::string_view kSettingsSection = "mm6r";

// What the player chooses (08-gameplay-systems.md): the window, the keys and
// the music's volume in percent.
struct Settings {
    DisplaySettings display;
    ControlKeys keys;
    int musicVolume = 0;
};

// The settings of the [mm6r] section of `file` over those of `defaults` (the
// section as shipped, ui/mm6r.ini): Fullscreen and Maximized (0 or 1),
// WindowWidth and WindowHeight (whole numbers from 1), MusicVolume (0 to
// 100), and each command of
// ControlKeys by its name, its keys by name with commas between them (no
// key: nothing after the =). A key of the section not known is an error.
[[nodiscard]] core::Result<Settings> readSettings(const IniFile& file, const IniFile& defaults,
                                                  std::string_view source);

// The window as the player left it, into the [mm6r] section of `file`.
void putDisplay(IniFile& file, const DisplaySettings& display);

} // namespace mm6r::app
