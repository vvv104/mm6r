#include "mm6r/app/shop_view.h"

#include "mm6r/rules/inventory.h"
#include "mm6r/ui/shapes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>

namespace mm6r::app {

namespace {

constexpr std::size_t kPerRow = 6;
// Where goods stand, as shares of the shelf's height: hanging from the top
// of a table of one row; on the two boards of a shelf (taken from the
// pictures, open-questions.md).
constexpr float kHangTop = 0.06f;
constexpr std::array<float, 2> kBoards{0.47f, 0.95f};
constexpr int kColumns = rules::kBagColumns;
constexpr int kRows = rules::kBagRows;
constexpr u32 kBagShade = 0x000000D0;

} // namespace

const render::Texture* ShopView::texture(const std::string& name) {
    auto found = m_textures.find(name);
    if (found == m_textures.end()) {
        const auto image = m_catalog->icon(name);
        found = m_textures
                    .emplace(name, image ? render::Texture(image.value(), render::Texture::Filter::Linear)
                                         : render::Texture())
                    .first;
    }
    return found->second.valid() ? &found->second : nullptr;
}

void ShopView::drawGoods(render::Canvas& canvas, Vec2 position, Vec2 size, std::string_view shelf,
                         std::span<const std::string> icons) {
    m_goods.clear();
    m_bag.reset();
    const auto* board = texture(std::string(shelf));
    if (board == nullptr) {
        return;
    }
    const Vec2 native(board->size());
    const float scale = std::min(size.x / native.x, size.y / native.y);
    const Vec2 drawn = native * scale;
    const Vec2 corner = position + ((size - drawn) / 2.0f);
    const std::array<render::Canvas::Quad, 1> quad{{{.position = corner, .size = drawn}}};
    canvas.draw(*board, quad);
    m_box = {corner, drawn};
    const bool hanging = icons.size() <= kPerRow;
    const float slot = drawn.x / static_cast<float>(kPerRow);
    for (std::size_t i = 0; i < icons.size(); ++i) {
        const auto* item = texture(icons[i]);
        if (item == nullptr) {
            m_goods.emplace_back(Vec2(0.0f), Vec2(0.0f));
            continue;
        }
        const Vec2 itemSize = Vec2(item->size()) * scale;
        const float middle = corner.x + ((static_cast<float>(i % kPerRow) + 0.5f) * slot);
        const float top =
            hanging ? corner.y + (drawn.y * kHangTop)
                    : corner.y + (drawn.y * kBoards.at(std::min<std::size_t>(i / kPerRow, 1))) - itemSize.y;
        const Vec2 at(middle - (itemSize.x / 2.0f), top);
        const std::array<render::Canvas::Quad, 1> good{{{.position = at, .size = itemSize}}};
        canvas.draw(*item, good);
        m_goods.emplace_back(at, itemSize);
    }
}

void ShopView::drawItems(render::Canvas& canvas, Vec2 corner, float cell, int columns,
                         std::span<const BagItem> items) {
    for (const auto& entry : items) {
        const auto* item = texture(entry.icon);
        if (item == nullptr) {
            continue;
        }
        const auto shape = rules::shapeOfIcon(item->size().x, item->size().y);
        const int column = static_cast<int>(entry.cell) % columns;
        const int row = static_cast<int>(entry.cell) / columns;
        const Vec2 top = corner + (Vec2(static_cast<float>(column), static_cast<float>(row)) * cell);
        const Vec2 room(static_cast<float>(shape.columns) * cell, static_cast<float>(shape.rows) * cell);
        // At the grid's scale: 32 pixels of an icon a cell.
        constexpr float kIconCell = 32.0f;
        const Vec2 itemSize = Vec2(item->size()) * (cell / kIconCell);
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = top + ((room - itemSize) / 2.0f), .size = itemSize}}};
        canvas.draw(*item, quad);
    }
}

void ShopView::drawBag(render::Canvas& canvas, Vec2 position, Vec2 size, std::span<const BagItem> items) {
    m_goods.clear();
    m_columns = kColumns;
    m_rows = kRows;
    // As the character window shows it: the leather and on it the cells of
    // the bag (fr_inven, 32 pixels a cell), 6 and 8 pixels in.
    const auto* leather = texture("leather");
    const auto* cells = texture("fr_inven");
    if (leather == nullptr || cells == nullptr) {
        const float cell = std::min(size.x / kColumns, size.y / kRows) * 0.9f;
        const Vec2 whole(cell * kColumns, cell * kRows);
        const Vec2 corner = position + ((size - whole) / 2.0f);
        canvas.fill(corner, whole, kBagShade);
        m_box = {corner, whole};
        m_bag = std::pair{corner, cell};
        drawItems(canvas, corner, cell, kColumns, items);
        return;
    }
    const Vec2 native(leather->size());
    const float scale = std::min(size.x / native.x, size.y / native.y);
    const Vec2 drawn = native * scale;
    const Vec2 place = position + ((size - drawn) / 2.0f);
    const std::array<render::Canvas::Quad, 1> back{{{.position = place, .size = drawn}}};
    canvas.draw(*leather, back);
    constexpr Vec2 kCellsAt{6.0f, 8.0f};
    const Vec2 corner = place + (kCellsAt * scale);
    const std::array<render::Canvas::Quad, 1> grid{
        {{.position = corner, .size = Vec2(cells->size()) * scale}}};
    canvas.draw(*cells, grid);
    constexpr float kIconCell = 32.0f;
    const float cell = kIconCell * scale;
    m_box = {place, drawn};
    m_bag = std::pair{corner, cell};
    drawItems(canvas, corner, cell, kColumns, items);
}

void ShopView::drawGrid(render::Canvas& canvas, Vec2 position, Vec2 size, std::string_view picture,
                        int columns, int rows, std::span<const BagItem> items) {
    m_goods.clear();
    m_bag.reset();
    m_columns = columns;
    m_rows = rows;
    const auto* back = texture(std::string(picture));
    if (back == nullptr || columns <= 0 || rows <= 0) {
        return;
    }
    const Vec2 native(back->size());
    const float scale = std::min(size.x / native.x, size.y / native.y);
    const Vec2 drawn = native * scale;
    const Vec2 place = position + ((size - drawn) / 2.0f);
    const std::array<render::Canvas::Quad, 1> quad{{{.position = place, .size = drawn}}};
    canvas.draw(*back, quad);
    m_box = {place, drawn};
    // The grid in the middle of the picture (taken; open-questions.md).
    constexpr float kIconCell = 32.0f;
    const float cell = kIconCell * scale;
    const Vec2 whole(cell * static_cast<float>(columns), cell * static_cast<float>(rows));
    const Vec2 corner = place + ((drawn - whole) / 2.0f);
    m_bag = std::pair{corner, cell};
    drawItems(canvas, corner, cell, columns, items);
}

void ShopView::drawClose(render::Canvas& canvas, float scale) {
    const auto* button = texture("buttexi1");
    if (button == nullptr) {
        m_close = {};
        return;
    }
    const Vec2 size = Vec2(button->size()) * scale;
    const auto& [corner, box] = m_box;
    constexpr Vec2 kExitAt{385.0f, 309.0f};
    const Vec2 at = corner + (kExitAt * scale);
    const std::array<render::Canvas::Quad, 1> quad{{{.position = at, .size = size}}};
    canvas.draw(*button, quad);
    m_close = {at, size};
}

void ShopView::drawFrame(render::Canvas& canvas, float scale) {
    constexpr float kThickness = 7.0f;
    constexpr u32 kRim = 0xA0A0A0FF;
    const float thickness = kThickness * scale;
    const auto& [corner, box] = m_box;
    const Vec2 outer = box + Vec2(2.0f * thickness);
    const IVec2 size(static_cast<int>(std::lround(outer.x)), static_cast<int>(std::lround(outer.y)));
    if (size.x <= 0 || size.y <= 0) {
        return;
    }
    if (size != m_frameSize) {
        const auto image =
            m_catalog->made().get(std::format("frame:{}x{}:{}", size.x, size.y, thickness), [&] {
                return ui::rectFrame(static_cast<u32>(size.x), static_cast<u32>(size.y), thickness);
            });
        m_frame = render::Texture(image, render::Texture::Filter::Linear);
        m_frameSize = size;
    }
    const std::array<render::Canvas::Quad, 1> quad{{{.position = corner - Vec2(thickness), .size = outer}}};
    canvas.draw(m_frame, quad, kRim);
}

bool ShopView::closeAt(Vec2 point) const {
    const auto& [at, size] = m_close;
    return point.x >= at.x && point.y >= at.y && point.x < at.x + size.x && point.y < at.y + size.y;
}

std::optional<std::size_t> ShopView::goodsAt(Vec2 point) const {
    for (std::size_t i = m_goods.size(); i-- > 0;) {
        const auto& [at, size] = m_goods[i];
        if (point.x >= at.x && point.y >= at.y && point.x < at.x + size.x && point.y < at.y + size.y) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<std::size_t> ShopView::cellAt(Vec2 point) const {
    if (!m_bag) {
        return std::nullopt;
    }
    const auto [corner, cell] = *m_bag;
    const Vec2 local = (point - corner) / cell;
    if (local.x < 0.0f || local.y < 0.0f || local.x >= static_cast<float>(m_columns) ||
        local.y >= static_cast<float>(m_rows)) {
        return std::nullopt;
    }
    return (static_cast<std::size_t>(local.y) * static_cast<std::size_t>(m_columns)) +
           static_cast<std::size_t>(local.x);
}

} // namespace mm6r::app
