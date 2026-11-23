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

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::app {

// The character window (06-ui-overlay.md): its pages as the original lays
// them out (ui/layouts/character_<page>.json), over the world, in the frame
// of the original's 640x480 scaled to the screen's height and centred; the
// buttons at its bottom turn the pages.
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

    // Does a command of the window: page.<name> shows that page. Whether it
    // was the window's.
    bool command(std::string_view command);

    // Shows the first page (stats).
    void reset() noexcept { m_page = 0; }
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
};

} // namespace mm6r::app
