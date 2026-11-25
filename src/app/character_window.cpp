#include "mm6r/app/character_window.h"

#include <algorithm>
#include <array>
#include <fstream>
#include <iterator>
#include <utility>

namespace mm6r::app {

namespace {

// The frame of the original that the window is laid out in.
constexpr Vec2 kFrame{640.0f, 480.0f};

// The pages, in the order of the window's buttons.
constexpr std::array<std::string_view, 3> kPages = {"stats", "skills", "inventory"};

constexpr std::string_view kPageCommand = "page.";

} // namespace

core::Result<std::unique_ptr<CharacterWindow>> CharacterWindow::open(const assets::AssetCatalog& catalog,
                                                                     const assets::FontAtlas& font,
                                                                     const render::Texture& fontTexture,
                                                                     const std::filesystem::path& layouts,
                                                                     ui::Strings strings) {
    std::vector<std::pair<std::string, ui::Node>> pages;
    for (const auto page : kPages) {
        const auto file = layouts / ("character_" + std::string(page) + ".json");
        std::ifstream in(file, std::ios::binary);
        if (!in) {
            return core::makeError("cannot open", file.generic_string());
        }
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto node = ui::parseLayout(text, file.generic_string());
        if (!node) {
            return node.error();
        }
        pages.emplace_back(page, std::move(node).value());
    }
    return std::unique_ptr<CharacterWindow>(
        new CharacterWindow(std::move(pages), std::move(strings), ui::Painter(catalog, font, fontTexture)));
}

void CharacterWindow::draw(render::Canvas& canvas, IVec2 viewport, const ui::Bindings& bindings) {
    const Vec2 screen(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = screen.y / kFrame.y;
    const Vec2 size = kFrame * scale;
    const Vec2 position((screen.x - size.x) / 2.0f, 0.0f);
    m_position = position;
    m_scale = scale;
    m_placed = ui::arrange(m_pages[m_page].second, position, size, scale, bindings);
    m_painter.draw(canvas, m_placed, scale, m_strings, bindings);
}

std::optional<std::string> CharacterWindow::commandAt(Vec2 point) const {
    const auto* button = ui::buttonAt(m_placed, point);
    if (button == nullptr) {
        return std::nullopt;
    }
    return button->node->command;
}

std::optional<std::size_t> CharacterWindow::bagCellAt(Vec2 point) const {
    const auto cell = ui::gridCellAt(m_placed, point);
    return cell ? std::optional<std::size_t>(cell->cell) : std::nullopt;
}

std::optional<Vec2> CharacterWindow::toDollUnits(Vec2 point) const {
    const auto found = std::ranges::find_if(m_placed, [](const ui::Placed& p) { return p.node->id == "dollPanel"; });
    if (found == m_placed.end()) {
        return std::nullopt;
    }
    const auto end = found->position + found->size;
    if (point.x < found->position.x || point.y < found->position.y || point.x >= end.x || point.y >= end.y) {
        return std::nullopt;
    }
    return found->node->origin + ((point - found->position) / m_scale);
}

bool CharacterWindow::command(std::string_view command) {
    if (!command.starts_with(kPageCommand)) {
        return false;
    }
    const auto name = command.substr(kPageCommand.size());
    const auto found = std::ranges::find(m_pages, name, &std::pair<std::string, ui::Node>::first);
    if (found != m_pages.end()) {
        m_page = static_cast<std::size_t>(found - m_pages.begin());
        m_placed.clear();
    }
    return true;
}

} // namespace mm6r::app
