#pragma once

#include "mm6r/app/controls.h"
#include "mm6r/app/settings.h"
#include "mm6r/platform/window.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mm6r::app {

// The settings window's pages (06-ui-overlay.md; the user's design): the
// window, the sound, the keys and the mouse, and the game's enhancements.
enum class SettingsTab : std::uint8_t { Video, Audio, Controls, Enhanced };

// The volumes of the Audio page: the original's three sliders.
enum class Volume : std::uint8_t { Sound, Music, Voice };

// The two layouts of the keys the Controls page offers (the user's design):
// mm6r's (ControlKeys as it is) and the original's (classicKeys).
enum class KeyPreset : std::uint8_t { Modern, Classic };

// The keys of a preset.
[[nodiscard]] ControlKeys presetKeys(KeyPreset preset);

// What the settings window holds while it is open: the settings as they are
// changed, the page shown, the first row of the keys' list shown, and the
// slot waiting for a key to be bound. Every change is the settings' at once.
class SettingsModel {
public:
    // The rows of the keys' list shown at a time.
    static constexpr std::size_t kRows = 11;
    // A volume's highest level: the original's slider has ten, 0 to 9 (read
    // from the exe, 0x42c179 on), each a ninth of the whole here.
    static constexpr int kLevels = 9;
    // The level of a volume in percent, and the percent of a level.
    [[nodiscard]] static int level(int percent) noexcept;
    [[nodiscard]] static int percentOf(int level) noexcept;
    // The mouse's speeds, percent, by the levels of the original's volume
    // slider it is shown on: finer below the whole speed.
    static constexpr std::array<int, kLevels + 1> kMouseSpeeds{25, 50, 75, 100, 150, 200, 250, 300, 350, 400};
    // The level of a mouse speed: the nearest of kMouseSpeeds.
    [[nodiscard]] static int mouseLevel(int speed) noexcept;

    // Opens on `settings`, at the page it was last left on, the list at its top.
    void open(const Settings& settings);
    // The settings as they were when it opened (Back: the changes undone).
    [[nodiscard]] const Settings& opened() const noexcept { return m_opened; }
    [[nodiscard]] const Settings& settings() const noexcept { return m_settings; }
    // Whether anything was changed since the last call.
    [[nodiscard]] bool takeChanged() noexcept;

    [[nodiscard]] SettingsTab tab() const noexcept { return m_tab; }
    // Turns to `tab`, a wait for a key ended.
    void setTab(SettingsTab tab) noexcept;

    // A volume `steps` levels up (positive) or down, 0 to 9; or set at once
    // in percent.
    void stepVolume(Volume volume, int steps) noexcept;
    void setVolume(Volume volume, int percent) noexcept;
    [[nodiscard]] int volume(Volume volume) const noexcept;

    // The mouse's speed `steps` levels up or down from its nearest, or set at
    // a level (0 to 9); its inversion on and off.
    void stepMouseSpeed(int steps) noexcept;
    void setMouseLevel(int level) noexcept;
    void toggleInvertMouse() noexcept;
    // The footsteps, the blows told and the running always, each on and off.
    void toggleWalkSound() noexcept;
    void toggleBilinearFiltering() noexcept;
    void toggleShowDamage() noexcept;
    // The outline of the one aimed at, and the intro's videos skipped, each on and off.
    void toggleShowOutline() noexcept;
    void toggleSkipIntro() noexcept;
    // The system's pointer or the game's arrow.
    void toggleUseSystemCursor() noexcept;
    void toggleAlwaysRun() noexcept;
    void toggleJumpFlies() noexcept;

    // The keys of `preset` for every command, and running always (Modern) or
    // not (Classic); the preset the keys and the running are now, nullopt for
    // the player's own.
    void applyPreset(KeyPreset preset);
    [[nodiscard]] std::optional<KeyPreset> preset() const;

    // The first command of the list shown; the list `rows` rows down
    // (positive) or up, no further than its last row at the bottom.
    [[nodiscard]] std::size_t top() const noexcept { return m_top; }
    void scroll(int rows) noexcept;

    // The slot `slot` of the command at row `row` of those shown waits for a
    // key (a click on it); a click on the slot that waits ends the wait.
    void wait(std::size_t row, std::size_t slot) noexcept;
    struct Waiting {
        std::size_t command; // of commands()
        std::size_t slot;
    };
    [[nodiscard]] std::optional<Waiting> waiting() const noexcept { return m_waiting; }
    // While a slot waits: a key pressed or a mouse button binds it, Escape
    // takes its key off, the right button lets it be (neither is ever bound);
    // whether `event` was taken so.
    [[nodiscard]] bool handleWaiting(const platform::Event& event);

private:
    Settings m_opened;
    Settings m_settings;
    SettingsTab m_tab = SettingsTab::Video;
    std::size_t m_top = 0;
    std::optional<Waiting> m_waiting;
    bool m_changed = false;
};

} // namespace mm6r::app
