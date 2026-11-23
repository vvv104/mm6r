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

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mm6r::app {

// The character window (06-ui-overlay.md): its stats page as the original
// lays it out (ui/layouts/character_stats.json), over the world, in the
// frame of the original's 640x480 scaled to the screen's height and centred.
class CharacterWindow {
public:
    // Reads the layout; `strings` are our own strings (lang/<language>.json).
    static core::Result<std::unique_ptr<CharacterWindow>>
    open(const assets::AssetCatalog& catalog, const assets::FontAtlas& font,
         const render::Texture& fontTexture, const std::filesystem::path& layout, ui::Strings strings);

    // Draws the window over a frame of `viewport` pixels with `bindings`
    // (ui::characterBindings), and keeps where its buttons went.
    void draw(render::Canvas& canvas, IVec2 viewport, const ui::Bindings& bindings);

    // The command of the button at `point` (pixels), as last drawn.
    [[nodiscard]] std::optional<std::string> commandAt(Vec2 point) const;

    [[nodiscard]] const ui::Strings& strings() const noexcept { return m_strings; }

private:
    CharacterWindow(ui::Node layout, ui::Strings strings, ui::Painter painter)
        : m_layout(std::move(layout)), m_strings(std::move(strings)), m_painter(std::move(painter)) {}

    ui::Node m_layout;
    ui::Strings m_strings;
    ui::Painter m_painter;
    std::vector<ui::Placed> m_placed; // as last drawn
};

} // namespace mm6r::app
