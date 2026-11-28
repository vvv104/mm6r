#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"
#include "mm6r/ui/character_card.h"
#include "mm6r/ui/item_card.h"
#include "mm6r/ui/label_info.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace mm6r::app {

// The window a right click held shows (06-ui-overlay.md): the original's
// frame (its stone `parchment` in tiles, its corners and edges) of a size
// placed by the pointer, kept on the screen, and what it says, laid out as
// the exe lays it out on its 640 x 480, scaled to the screen's height.
// Needs `catalog` for its whole life.
class InfoPopup {
public:
    // Null without the fonts.
    static std::unique_ptr<InfoPopup> open(const assets::AssetCatalog& catalog);

    // The card of an item by the pointer (pixels) over a frame of `viewport`.
    void drawItem(render::Canvas& canvas, IVec2 viewport, Vec2 pointer, const ui::ItemCard& card);
    // A text in the middle of a window as wide as an item's card where it
    // would be, as high as its lines and its frame (at least 64).
    void drawNote(render::Canvas& canvas, IVec2 viewport, Vec2 pointer, std::string_view text);
    // The card of a character of the party where the exe puts it.
    void drawCharacter(render::Canvas& canvas, IVec2 viewport, const ui::CharacterCard& card);
    // What a label of the character window tells, below the pointer (above it
    // where it would leave the screen).
    void drawLabel(render::Canvas& canvas, IVec2 viewport, Vec2 pointer, const ui::LabelInfo& info);

private:
    struct Font {
        assets::FontAtlas atlas;
        render::Texture texture;
    };
    InfoPopup(const assets::AssetCatalog& catalog, Font title, Font lines, Font notes, Font text,
              Font heading)
        : m_catalog(&catalog), m_title(std::move(title)), m_lines(std::move(lines)),
          m_notes(std::move(notes)), m_text(std::move(text)), m_heading(std::move(heading)) {}

    // Where a window `size` big goes by the pointer at `mouse` (the
    // original's pixels) on a screen `screen` wide: beside it at `top`; one
    // that would leave the screen at a side below the pointer, at the bottom
    // above it (the exe's).
    [[nodiscard]] static Vec2 placed(Vec2 mouse, Vec2 screen, Vec2 size, float top);

    const render::Texture* icon(const std::string& name);
    // The frame at `at` of `size` (the original's pixels) at `scale`.
    void drawFrame(render::Canvas& canvas, Vec2 at, Vec2 size, float scale);
    // `text` from `at` (the original's pixels), each line no wider than
    // `width`; the height its lines take.
    static float write(render::Canvas& canvas, const Font& font, std::string_view text, Vec2 at, float width,
                       float scale, u32 ink);
    [[nodiscard]] static float height(const Font& font, std::string_view text, float width);
    // The icon `name` at `at` (the original's pixels), its own size.
    void drawIcon(render::Canvas& canvas, const std::string& name, Vec2 at, float scale);

    const assets::AssetCatalog* m_catalog;
    Font m_title;                                                // arrus
    Font m_lines;                                                // comic
    Font m_notes;                                                // smallnum
    Font m_text;                                                 // lucida: a note's
    Font m_heading;                                              // create: a label's title
    std::map<std::string, render::Texture, std::less<>> m_icons; // an empty one for a name not found
};

} // namespace mm6r::app
