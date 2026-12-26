#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"
#include "mm6r/ui/layout.h"
#include "mm6r/ui/painter.h"
#include "mm6r/ui/strings.h"

#include <array>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::app {

// The width of the widest of `root`'s children (units): the page of a
// character window, wider than the original's 640.
[[nodiscard]] float widestChild(const ui::Node& root);

// The character window (06-ui-overlay.md): its pages as the original lays
// them out (ui/layouts/character_<page>.json), over the world, in the frame
// of the original's 640x480 scaled to the screen's height and centred; the
// buttons at its bottom turn the pages, ours of the modifiers second.
class CharacterWindow {
public:
    // Reads the layouts of the pages from `layouts`; `strings` are our own
    // strings (lang/<language>.json).
    static core::Result<std::unique_ptr<CharacterWindow>>
    open(const assets::AssetCatalog& catalog, const assets::FontAtlas& font,
         const render::Texture& fontTexture, const std::filesystem::path& layouts, ui::Strings strings);

    // Draws the page shown over a frame of `viewport` pixels with `bindings`
    // (ui::characterBindings), and keeps where its buttons went.
    void draw(render::Canvas& canvas, IVec2 viewport, const ui::Bindings& bindings);

    // The command of the button at `point` (pixels), as last drawn.
    [[nodiscard]] std::optional<std::string> commandAt(Vec2 point) const;
    // The cell of the bag at `point`, as last drawn.
    [[nodiscard]] std::optional<std::size_t> bagCellAt(Vec2 point) const;
    // `point` (pixels) in the units of the window's frame, as last drawn.
    [[nodiscard]] Vec2 toUnits(Vec2 point) const noexcept { return (point - m_position) / m_scale; }
    // The first line shown of the list whose lines are <line>.<n> (award, mod).
    [[nodiscard]] std::size_t top(std::string_view line) const noexcept {
        for (const auto& list : m_lists) {
            if (list.line == line) {
                return list.top;
            }
        }
        return 0;
    }
    // Pixels a unit, as last drawn.
    [[nodiscard]] float scale() const noexcept { return m_scale; }
    // `point` in the original's units of the paper doll (where its items are
    // worn: the panel "dollPanel" moved them), if it is on the doll.
    [[nodiscard]] std::optional<Vec2> toDollUnits(Vec2 point) const;

    // Does a command of the window: page.<name> shows that page, awards.up
    // and awards.down scroll the awards by a line, mods.up and mods.down the
    // modifiers on their page. Whether it was the window's.
    bool command(std::string_view command);

    // Shows the first page (stats).
    void reset() noexcept {
        m_page = 0;
        for (auto& list : m_lists) {
            list.top = 0;
        }
    }
    // Shows the next page of the buttons, after the last the first.
    void nextPage() noexcept;
    [[nodiscard]] std::string_view page() const noexcept { return m_pages[m_page].first; }

    [[nodiscard]] const ui::Strings& strings() const noexcept { return m_strings; }

private:
    CharacterWindow(std::vector<std::pair<std::string, ui::Node>> pages, ui::Strings strings,
                    ui::Painter painter)
        : m_pages(std::move(pages)), m_strings(std::move(strings)), m_painter(std::move(painter)) {}

    std::vector<std::pair<std::string, ui::Node>> m_pages; // by name
    std::size_t m_page = 0;
    ui::Strings m_strings;
    ui::Painter m_painter;
    std::vector<ui::Placed> m_placed; // as last drawn
    // A list that scrolls: line.<n> of a page stands for all.<top + n>, of
    // all.count (as last drawn); the page shows `lines` of them (its labels of
    // line.<n>).
    struct List {
        std::string_view line;
        std::string_view all;
        std::string_view scroll; // <scroll>.up and <scroll>.down move it by a line
        std::size_t top = 0;
        std::size_t count = 0;
        std::size_t lines = 0;
    };
    // The awards, and the modifiers on their page.
    std::array<List, 2> m_lists{{{.line = "award", .all = "awards", .scroll = "awards"},
                                 {.line = "mod", .all = "modLines", .scroll = "mods"}}};
    Vec2 m_position{0.0f}; // of the frame, as last drawn
    float m_scale = 1.0f;
};

} // namespace mm6r::app
