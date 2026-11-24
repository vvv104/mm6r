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
// shelf, or the bag of the character who sells; and what the pointer is on.
// Needs `catalog` for its whole life.
class ShopView {
public:
    explicit ShopView(const assets::AssetCatalog& catalog) : m_catalog(&catalog) {}

    // The goods (their icons) on `shelf` (an icon of icons.lod) over the
    // area at `position` of `size` pixels: the shelf fitted to the area and
    // centred, the goods at the shelf's scale, up to six a row — one row
    // hanging from the top of the shelf, two standing on its boards.
    void drawGoods(render::Canvas& canvas, Vec2 position, Vec2 size, std::string_view shelf,
                   std::span<const std::string> icons);

    // A bag of 14 x 9 cells over the area, each item (its icon and top left
    // cell) in the middle of the cells it covers.
    struct BagItem {
        std::string icon;
        std::size_t cell = 0;
    };
    void drawBag(render::Canvas& canvas, Vec2 position, Vec2 size, std::span<const BagItem> items);

    // What `point` (pixels) is on, as last drawn: one of the goods (its
    // index), a cell of the bag.
    [[nodiscard]] std::optional<std::size_t> goodsAt(Vec2 point) const;
    [[nodiscard]] std::optional<std::size_t> cellAt(Vec2 point) const;

private:
    const render::Texture* texture(const std::string& name);

    const assets::AssetCatalog* m_catalog;
    std::map<std::string, render::Texture, std::less<>> m_textures; // an empty one for a name not found
    std::vector<std::pair<Vec2, Vec2>> m_goods;                     // where each is: top left, size
    std::optional<std::pair<Vec2, float>> m_bag;                    // its top left and cell size
};

} // namespace mm6r::app
