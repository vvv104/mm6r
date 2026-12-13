#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/core/image.h"
#include "mm6r/core/types.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mm6r::app {

// A save of the original as the Load window lists it (read from the exe):
// header.bin's name and map file and the time, image.pcx its picture; one
// without the picture is listed, nameless, and cannot be loaded.
struct SaveSlot {
    std::filesystem::path file{};
    bool autosave = false; // AutoSave.MM6: named by GLOBAL.TXT 16, not by its header
    std::string name{};
    std::string map{}; // as MapStats.txt names it (oute3.odm)
    std::uint64_t ticks = 0;
    std::optional<core::Image> picture{};
    [[nodiscard]] bool loadable() const noexcept { return picture.has_value(); }
};

// The saves of `dir` the Load window lists (read from the exe): AutoSave.MM6
// first, then save000.mm6 to save<slots - 1>.mm6 that are there, in order,
// with no gaps.
[[nodiscard]] std::vector<SaveSlot> listSaves(const std::filesystem::path& dir, int slots);

// Where the Load window's list is (read from the exe): the first row shown
// and the slot picked, kept from one opening to the next, and the slot last
// clicked, whose second click loads it.
class LoadList {
public:
    static constexpr int kRows = 7;

    // Opened on `count` slots: none clicked; a list scrolled past them back
    // to the first.
    void open(std::size_t count) noexcept;
    [[nodiscard]] int top() const noexcept { return m_top; }
    [[nodiscard]] int selected() const noexcept { return m_selected; }
    // The arrows: a row up, down until the last slot is the first row.
    void up() noexcept;
    void down() noexcept;
    // A click on row `row` of those shown picks its slot; whether it was
    // the slot clicked last, to be loaded. A row with no slot does nothing.
    [[nodiscard]] bool click(int row) noexcept;

private:
    std::size_t m_count = 0;
    int m_top = 0;
    int m_selected = 0;
    std::optional<int> m_clicked;
};

// The two lines of a save's time under its picture (read from the exe:
// "<weekday> <h>:<mm><am/pm>", "<day> <month> <year>").
struct SaveTimeTexts {
    std::vector<std::string> weekdays; // by GameClock::Date::weekday
    std::vector<std::string> months;   // January first
    std::string am;
    std::string pm;
};

// The Load window of the original (read from the exe), over the title
// (on its own picture, lsave640) or over the game (the window and its title
// strip where the game's menu stands). Needs `catalog` for its whole life.
class LoadWindow {
public:
    enum class Action : std::uint8_t { None, Pressed, Load, Close };

    static std::unique_ptr<LoadWindow> open(const assets::AssetCatalog& catalog);

    // Lists the saves anew (the exe reads them as the window opens).
    void show(std::vector<SaveSlot> slots, bool overTitle);
    [[nodiscard]] const std::vector<SaveSlot>& slots() const noexcept { return m_slots; }
    [[nodiscard]] const SaveSlot* selected() const noexcept;

    // An event at `pointer` (the game's pixels): Pressed for a button
    // pressed, to sound (the exe's), Close for Escape.
    [[nodiscard]] Action handle(const platform::Event& event, Vec2 pointer);
    // Time passing: once a button's pressed picture has shown, what it does
    // (Load the slot picked, Close for Cancel).
    [[nodiscard]] Action update(float seconds) noexcept;
    // `autosave` names AutoSave.MM6; `place` and the two lines of `time`
    // are those of the slot picked.
    void draw(render::Canvas& canvas, IVec2 viewport, const std::string& autosave, const std::string& place,
              const std::array<std::string, 2>& time);

private:
    std::optional<assets::FontAtlas> m_font;
    render::Texture m_fontTexture;
    render::Texture m_title;                        // lsave640
    render::Texture m_window;                       // loadsave
    render::Texture m_strip;                        // load_up
    std::vector<render::Texture> m_pressedPictures; // up, down, OK, Cancel
    std::vector<SaveSlot> m_slots;
    std::vector<render::Texture> m_pictures; // the slots' image.pcx
    LoadList m_list;
    bool m_overTitle = false;
    Vec2 m_origin{0.0f}; // the window's top left, the game's pixels
    float m_scale = 1.0f;
    std::optional<std::size_t> m_pressed; // a button's pressed picture shown
    float m_pressedLeft = 0.0f;
    std::optional<Action> m_after; // what the button pressed does once its picture has shown

    [[nodiscard]] Vec2 at(Vec2 point) const noexcept { return m_origin + (point * m_scale); }
};

} // namespace mm6r::app
