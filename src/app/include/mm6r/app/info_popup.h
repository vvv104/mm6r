#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/core/types.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"
#include "mm6r/ui/character_card.h"
#include "mm6r/ui/item_card.h"
#include "mm6r/ui/label_info.h"

#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace mm6r::app {

// What the card of a monster shows (06, read from the exe): its name (or
// that of one of the street), its picture in the pose it is in (`ticks`,
// 1/128 s, into it; MonsterMotion), lifted by its family's lift, and its
// hit points when the party may see them.
struct MonsterCard {
    std::string name;
    std::uint32_t kind = 0; // 1-based id in dmonlist.bin
    data::MonsterPose pose = data::MonsterPose::Standing;
    int ticks = 0;
    int lift = 0;
    std::optional<std::string> hitPoints; // the line "Hit Points: n"
    int health = 0;                       // its hit points now
    int fullHealth = 0;                   // and its full hit points (MONSTERS.TXT)
};

// The bar of a monster's health under its name on its card (read from the
// exe, FUN_00417ab0): as long as its full hit points, 25 to 200 pixels,
// filled as far as its hit points go, green above 0.67 of the full, yellow
// above 0.34, red below.
struct HealthBar {
    int length = 0;
    int filled = 0;
    std::string fill; // the icon of the fill: mhp_grn, mhp_yel or mhp_red
};
[[nodiscard]] HealthBar healthBar(int health, int fullHealth);

// What the card of a spell of the spellbook shows (06, read from the exe,
// FUN_0040c580): its picture of the book, its name, its description, what it
// does at each mastery (each by the word of the mastery), the name of its
// school and the spell points it costs the character at the character's
// mastery.
struct SpellCard {
    std::string picture; // <school>NNN, as in the book
    std::string name;
    std::string description;
    std::array<std::string, 3> masteries; // the words: Normal, Expert, Master (GLOBAL.TXT)
    std::array<std::string, 3> byMastery; // what it does at each
    std::string school;
    std::string costLabel; // "SP Cost" (GLOBAL.TXT)
    int cost = 0;
    // Under the rest, a line apart: what the book is to the selected
    // character (a guild's; the user's design), in the ink of `standingInk`;
    // empty for none.
    std::string standing{};
    u32 standingInk = 0xFFFFFFFF;
};

// A message scroll read, and the mouse button that put it on the character.
struct ScrollRead {
    std::string name;
    std::string text;
    platform::MouseButton button = platform::MouseButton::Left;
};
// Whether `event` closes it: its button let go, or Escape (the exe's).
[[nodiscard]] bool closes(const platform::Event& event, const ScrollRead& scroll) noexcept;

// Where the card of a spell `height` high stands (the exe's pixels; read from
// the exe, FUN_0040c580 and FUN_0040fae0): its left at 90, its top 30 below
// the pointer at `mouseY` in the upper part of the screen (to 250), else at
// 30; one that would leave the screen's 480 at the bottom 30 above the
// pointer, not above the screen.
[[nodiscard]] Vec2 spellCardPlace(float mouseY, float height) noexcept;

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
    // A text in the middle of a window at `at` of the exe's 640 x 480, `width`
    // wide, as high as its lines and its frame (at least 64).
    void drawMessage(render::Canvas& canvas, IVec2 viewport, Vec2 at, float width, std::string_view text);
    // What an event says while it waits (read from the exe): the text in arrus
    // on leather as wide as the exe's view under its end cap, as high as its
    // lines, its bottom at `bottom` of the exe's 480, in the middle.
    void drawPanel(render::Canvas& canvas, IVec2 viewport, float bottom, std::string_view text);
    // What a label of the character window tells, below the pointer (above it
    // where it would leave the screen), or at `top` of the exe's 480.
    void drawLabel(render::Canvas& canvas, IVec2 viewport, Vec2 pointer, const ui::LabelInfo& info,
                   std::optional<float> top = std::nullopt);
    // The card of a monster by the pointer, where the exe puts it.
    void drawMonster(render::Canvas& canvas, IVec2 viewport, Vec2 pointer, const MonsterCard& card);
    // The card of a spell of the spellbook, where the exe puts it in its
    // 640 x 480 in the middle of the screen's width.
    void drawSpell(render::Canvas& canvas, IVec2 viewport, Vec2 pointer, const SpellCard& card);
    // A message scroll read, as the exe shows it: at the top left of its
    // 640 x 480, its name in the middle above its text, over leather.
    void drawScroll(render::Canvas& canvas, IVec2 viewport, std::string_view title, std::string_view text);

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

    // A window of `text` with its top left at `at` (the original's pixels).
    void drawText(render::Canvas& canvas, Vec2 at, Vec2 size, float scale, std::string_view text);
    // The size of a window of `text`, `width` wide.
    [[nodiscard]] Vec2 textWindow(float width, std::string_view text) const;

    // `keyIndex0`: palette index 0 left out whatever its flags say (the
    // spellbook's pictures, as the exe draws them).
    const render::Texture* icon(const std::string& name, bool keyIndex0 = false);
    // A sprite of sprites.lod in a palette (0: its own), mirrored or not.
    const render::Texture* sprite(const std::string& name, int palette);
    // The frame at `at` of `size` (the original's pixels) at `scale`.
    void drawFrame(render::Canvas& canvas, Vec2 at, Vec2 size, float scale,
                   const std::string& background = "parchment");
    // `text` from `at` (the original's pixels), each line no wider than
    // `width`; the height its lines take.
    static float write(render::Canvas& canvas, const Font& font, std::string_view text, Vec2 at, float width,
                       float scale, u32 ink);
    [[nodiscard]] static float height(const Font& font, std::string_view text, float width);
    // As write and height, `text` with the marks of its colours
    // (coloured_text.h), the rest in `ink`.
    static float writeColoured(render::Canvas& canvas, const Font& font, std::string_view text, Vec2 at,
                               float width, float scale, u32 ink);
    [[nodiscard]] static float colouredHeight(const Font& font, std::string_view text, float width);
    // The icon `name` at `at` (the original's pixels), its own size, cut to
    // `width` from its left if given.
    void drawIcon(render::Canvas& canvas, const std::string& name, Vec2 at, float scale,
                  std::optional<float> width = std::nullopt);

    const assets::AssetCatalog* m_catalog;
    Font m_title;                                                     // arrus
    Font m_lines;                                                     // comic
    Font m_notes;                                                     // smallnum
    Font m_text;                                                      // lucida: a note's
    Font m_heading;                                                   // create: a label's title
    std::map<std::string, render::Texture, std::less<>> m_icons;      // an empty one for a name not found
    std::map<std::pair<std::string, int>, render::Texture> m_sprites; // likewise, by name and palette
};

} // namespace mm6r::app
