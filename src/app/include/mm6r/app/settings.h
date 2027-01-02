#pragma once

#include "mm6r/app/controls.h"
#include "mm6r/app/ini_file.h"
#include "mm6r/app/screen.h"
#include "mm6r/core/result.h"

#include <string>
#include <string_view>

namespace mm6r::app {

// mm6r's own section of mm6.ini; the original reads only its [Settings].
inline constexpr std::string_view kSettingsSection = "mm6r";

// What the player chooses (08-gameplay-systems.md; the settings window, 06):
// the window, the keys, the volumes of the music, the sounds and the voices
// in percent, and the mouse's speed in free look in percent of its own.
struct Settings {
    std::string chineseFont = "auto"; // auto, original or a Windows font family. Restart to apply.
    DisplaySettings display;
    ControlKeys keys;
    int musicVolume = 0;
    int soundVolume = 0;
    int voiceVolume = 0;
    int mouseSpeed = 0;
    bool bilinearFiltering = true;
    bool invertMouse = false;
    // Running unless told to walk (Controls::setAlwaysRun); the footsteps
    // heard (the exe's WalkSound, 0x6149e8); the party's blows told in the
    // status line (the exe's ShowDamage, 0x6149ec).
    bool alwaysRun = true;
    // The jump pressed again in the air with Fly flies up (Controls::setJumpFlies).
    bool jumpFlies = true;
    bool walkSound = true;
    bool showDamage = true;
    // The one aimed at outlined (InGame::aimAhead); aimed at and named all the same without.
    bool showOutline = true;
    // The game begins at the title, without the videos of the intro.
    bool skipIntro = false;
    // The system's pointer, not the arrow of the player's MM6.exe (GameCursors).
    bool useSystemCursor = true;
};

// The bounds of the mouse's speed, percent.
inline constexpr int kLeastMouseSpeed = 10;
inline constexpr int kMostMouseSpeed = 400;

// The settings of the [mm6r] section of `file` over those of `defaults` (the
// section as shipped, ui/mm6r.ini): Fullscreen, Maximized, BilinearFiltering, InvertMouse,
// AlwaysRun, JumpFlies, WalkSound, ShowDamage, ShowOutline, SkipIntro and UseSystemCursor (0 or 1),
// WindowWidth and WindowHeight (whole numbers from 1), MusicVolume, SoundVolume and VoiceVolume (0 to 100),
// MouseSpeed (10 to 400), ChineseFont (a Chinese edition's font: auto, original or a Windows font family;
// taken at the next start, written only when not auto),
// and each command of ControlKeys by its name, its keys by name with commas between
// them (no key: nothing after the =). A key of the section not known is an error.
[[nodiscard]] core::Result<Settings> readSettings(const IniFile& file, const IniFile& defaults,
                                                  std::string_view source);

// The window as the player left it, into the [mm6r] section of `file`.
void putDisplay(IniFile& file, const DisplaySettings& display);

// Every setting into the [mm6r] section of `file`, as readSettings reads them
// (the settings window, as it closes); the other sections let be.
void putSettings(IniFile& file, const Settings& settings);

} // namespace mm6r::app
