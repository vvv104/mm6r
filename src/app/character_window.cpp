#include "mm6r/app/character_window.h"

#include <fstream>
#include <iterator>
#include <utility>

namespace mm6r::app {

namespace {

// The frame of the original that the window is laid out in.
constexpr Vec2 kFrame{640.0f, 480.0f};

} // namespace

core::Result<std::unique_ptr<CharacterWindow>> CharacterWindow::open(const assets::AssetCatalog& catalog,
                                                                     const assets::FontAtlas& font,
                                                                     const render::Texture& fontTexture,
                                                                     const std::filesystem::path& layout,
                                                                     ui::Strings strings) {
    std::ifstream in(layout, std::ios::binary);
    if (!in) {
        return core::makeError("cannot open", layout.generic_string());
    }
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    auto node = ui::parseLayout(text, layout.generic_string());
    if (!node) {
        return node.error();
    }
    return std::unique_ptr<CharacterWindow>(new CharacterWindow(std::move(node).value(), std::move(strings),
                                                                ui::Painter(catalog, font, fontTexture)));
}

void CharacterWindow::draw(render::Canvas& canvas, IVec2 viewport, const ui::Bindings& bindings) {
    const Vec2 screen(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = screen.y / kFrame.y;
    const Vec2 size = kFrame * scale;
    const Vec2 position((screen.x - size.x) / 2.0f, 0.0f);
    m_placed = ui::arrange(m_layout, position, size, scale, bindings);
    m_painter.draw(canvas, m_placed, scale, m_strings, bindings);
}

std::optional<std::string> CharacterWindow::commandAt(Vec2 point) const {
    const auto* button = ui::buttonAt(m_placed, point);
    if (button == nullptr) {
        return std::nullopt;
    }
    return button->node->command;
}

} // namespace mm6r::app
