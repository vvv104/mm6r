#pragma once

#include "mm6r/app/places.h"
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
#include <span>
#include <string>
#include <vector>

namespace mm6r::app {

// A save of the original as the Load window lists it (read from the exe):
// header.bin's name and map file and the time, image.pcx its picture; one
// without the picture is listed, nameless, and cannot be loaded.
struct SaveSlot {
    std::filesystem::path file{}; // the Save window's: where it is written
    // Where it was read from, when not `file` (the game's own folder under
    // VirtualStore's, places.h).
    std::filesystem::path readFrom{};
    bool autosave = false; // AutoSave.MM6: named by GLOBAL.TXT 16, not by its header
    bool vacant = false;   // a place of the Save window with no save: `name` only says so
    std::string name{};
    std::string map{}; // as MapStats.txt names it (oute3.odm)
    std::uint64_t ticks = 0;
    std::filesystem::file_time_type written{}; // when the file was last written
    std::optional<core::Image> picture{};
    [[nodiscard]] bool loadable() const noexcept { return picture.has_value(); }
};

// The saves of `dir` the Load window lists (read from the exe): AutoSave.MM6
// first, then save000.mm6 to save<slots - 1>.mm6 that are there, in order,
// with no gaps.
[[nodiscard]] std::vector<SaveSlot> listSaves(const SharedFolder& folder, int slots);
[[nodiscard]] std::vector<SaveSlot> listSaves(const std::filesystem::path& dir, int slots);
// The places the Save window lists (read from the exe): save000.mm6 to
// save<slots - 1>.mm6 each at its own, one with no save named `empty`; the
// autosave is not among them.
[[nodiscard]] std::vector<SaveSlot> listPlaces(const SharedFolder& folder, int slots,
                                               const std::string& empty);
[[nodiscard]] std::vector<SaveSlot> listPlaces(const std::filesystem::path& dir, int slots,
                                               const std::string& empty);

// The last save made among `slots`: the one last written, neither the
// autosave nor one that cannot be loaded; nullopt with none.
[[nodiscard]] std::optional<std::size_t> lastSaved(std::span<const SaveSlot> slots);

// The place among `places` that is the file `file`, the autosave never
// (the same path, the letters' case aside); nullopt with none. The quick
// save writes into the save the game was loaded from or last saved into
// (the user's rule).
[[nodiscard]] std::optional<std::size_t> slotOf(std::span<const SaveSlot> places,
                                                const std::filesystem::path& file);

// Where the Load window's list is (read from the exe): the first row shown
// and the slot picked, kept from one opening to the next, and the slot last
// clicked, whose second click loads it. The Save window has the same list.
class LoadList {
public:
    static constexpr int kRows = 7;

    // Opened on `count` slots: none clicked; a list scrolled past them back
    // to the first. `lastTop` the furthest the first row goes (the last
    // slot if none given: the Load window's).
    void open(std::size_t count, std::optional<int> lastTop = std::nullopt) noexcept;
    [[nodiscard]] int top() const noexcept { return m_top; }
    [[nodiscard]] int selected() const noexcept { return m_selected; }
    // The arrows: a row up, down until the last slot is the first row.
    void up() noexcept;
    void down() noexcept;
    // Picks `slot`, scrolled into the rows.
    void pick(int slot) noexcept;
    // A click on row `row` of those shown picks its slot; whether it was
    // the slot clicked last, to be loaded. A row with no slot does nothing.
    [[nodiscard]] bool click(int row) noexcept;

private:
    std::size_t m_count = 0;
    int m_lastTop = 0;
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
// The Save window is the same one over the game with another title: a click
// on the slot picked types its name, up to 19 letters after the one it has;
// Enter or OK saves, Escape ends the typing, then the window. Ours: a place
// with no save has its name typed from nothing, OK on it begins that, and
// nothing is saved without a name.
class LoadWindow {
public:
    enum class Action : std::uint8_t { None, Pressed, Load, Save, Close };
    enum class Purpose : std::uint8_t { Load, LoadOverTitle, Save };

    static std::unique_ptr<LoadWindow> open(const assets::AssetCatalog& catalog);

    // Lists the saves anew (the exe reads them as the window opens), the
    // last one made picked (the user's rule).
    void show(std::vector<SaveSlot> slots, Purpose purpose);
    [[nodiscard]] Purpose purpose() const noexcept { return m_purpose; }
    [[nodiscard]] const std::vector<SaveSlot>& slots() const noexcept { return m_slots; }
    [[nodiscard]] const SaveSlot* selected() const noexcept;
    // The name typed, else that of the slot picked (as the files keep it).
    [[nodiscard]] std::string name() const;
    [[nodiscard]] bool typing() const noexcept { return m_typed.has_value(); }

    // An event at `pointer` (the game's pixels): Pressed for a button
    // pressed, to sound (the exe's), Close for Escape.
    [[nodiscard]] Action handle(const platform::Event& event, Vec2 pointer);
    // Time passing: once a button's pressed picture has shown, what it does
    // (Load the slot picked, Save to it, Close for Cancel).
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
    render::Texture m_saveStrip;                    // save_up
    std::vector<render::Texture> m_pressedPictures; // up, down, OK, Cancel
    std::vector<SaveSlot> m_slots;
    std::vector<render::Texture> m_pictures; // the slots' image.pcx
    LoadList m_list;
    Purpose m_purpose = Purpose::Load;
    std::optional<std::string> m_typed; // the name of the slot picked being typed
    double m_seconds = 0.0;             // for the typing's cursor
    Vec2 m_origin{0.0f};                // the window's top left, the game's pixels
    float m_scale = 1.0f;
    std::optional<std::size_t> m_pressed; // a button's pressed picture shown
    float m_pressedLeft = 0.0f;
    std::optional<Action> m_after; // what the button pressed does once its picture has shown

    // Whether the slot picked has a name to be saved under; if not, it is
    // being typed from here on.
    [[nodiscard]] bool named();
    // A key or text while a name is typed.
    [[nodiscard]] Action typed(const platform::Event& event);
    [[nodiscard]] Vec2 at(Vec2 point) const noexcept { return m_origin + (point * m_scale); }
};

} // namespace mm6r::app
