#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <cstddef>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::app {

// What a shop shows over its interior (06-ui-overlay.md): its goods on its
// shelf, the bag of the character who sells, or a chest's inside; and what
// the pointer is on.
// Needs `catalog` for its whole life.
class ShopView {
public:
    explicit ShopView(const assets::AssetCatalog& catalog) : m_catalog(&catalog) {}

    // Where one of the goods goes on a shelf with places (rules::ShopRow): the
    // middle of its place across the shelf's picture and the row it hangs
    // from (its top) or stands on (its bottom), in the picture's pixels.
    struct Spot {
        float x = 0.0f;
        float y = 0.0f;
        bool hang = false;
    };
    // The goods (their icons; an empty one: an empty place) on `shelf` (an
    // icon of icons.lod) over the area at `position` of `size` pixels: the
    // shelf fitted to the area and centred, the goods at the shelf's scale,
    // each at its spot; without spots up to six a row — one row hanging from
    // the top of the shelf, two standing on its boards.
    void drawGoods(render::Canvas& canvas, Vec2 position, Vec2 size, std::string_view shelf,
                   std::span<const std::string> icons, std::span<const Spot> spots = {});

    // A bag of 14 x 9 cells over the area, each item (its icon and top left
    // cell) in the middle of the cells it covers; one not identified green,
    // a broken one red, as the original shows them.
    struct BagItem {
        std::string icon;
        std::size_t cell = 0;
        bool unidentified = false;
        bool broken = false;
    };
    void drawBag(render::Canvas& canvas, Vec2 position, Vec2 size, std::span<const BagItem> items);
    // A grid of `columns` x `rows` cells of 32 pixels of `picture` (an icon
    // of icons.lod: a chest's inside), the picture fitted to the area and the
    // grid at `gridAt` of its pixels (nullopt: in its middle) at its scale;
    // the items as in a bag.
    void drawGrid(render::Canvas& canvas, Vec2 position, Vec2 size, std::string_view picture, int columns,
                  int rows, std::span<const BagItem> items, std::optional<Vec2> gridAt = std::nullopt);

    // What `point` (pixels) is on, as last drawn: one of the goods (its
    // index), a cell of the bag.
    [[nodiscard]] std::optional<std::size_t> goodsAt(Vec2 point) const;
    [[nodiscard]] std::optional<std::size_t> cellAt(Vec2 point) const;
    // The way out of the chest drawn last: the chest's exit oval of the
    // original (BUTTESC2, its corners transparent) where the exe puts it
    // (384, 310 of its 460 x 344), at `scale` (screen pixels to the
    // original's); whether `point` is on it.
    void drawClose(render::Canvas& canvas, float scale);
    // Above it, a chest's Take All and above that Take All Gold (the user's
    // design): the exit's oval with our marks pressed in; and whether `point`
    // is on either.
    void drawTakeAll(render::Canvas& canvas, float scale);
    [[nodiscard]] bool takeAllAt(Vec2 point) const;
    [[nodiscard]] bool takeGoldAt(Vec2 point) const;
    [[nodiscard]] bool closeAt(Vec2 point) const;

private:
    // An icon, `keyIndex0`: its palette's first colour transparent.
    const render::Texture* texture(const std::string& name, bool keyIndex0 = false);
    void drawItems(render::Canvas& canvas, Vec2 corner, float cell, int columns,
                   std::span<const BagItem> items);

    const assets::AssetCatalog* m_catalog;
    std::map<std::string, render::Texture, std::less<>> m_textures; // an empty one for a name not found
    std::vector<std::pair<Vec2, Vec2>> m_goods;                     // where each is: top left, size
    std::optional<std::pair<Vec2, float>> m_bag;                    // the grid's top left and cell size
    std::pair<Vec2, Vec2> m_box{};                                  // the box drawn last: top left, size
    std::pair<Vec2, Vec2> m_close{};
    // A pressed button of the chest: its texture, whether it was made, where
    // it was drawn last (top left, size).
    struct Pressed {
        render::Texture texture;
        bool tried = false;
        std::pair<Vec2, Vec2> drawn{};
    };
    Pressed m_takeAll;
    Pressed m_takeGold;
    // Draws `button` with `engraving` at `at` of the box (the original's pixels).
    void drawPressed(render::Canvas& canvas, float scale, Pressed& button, int engraving,
                     std::string_view name, Vec2 at);
    int m_columns = 14; // of the grid drawn last
    int m_rows = 9;
};

} // namespace mm6r::app
