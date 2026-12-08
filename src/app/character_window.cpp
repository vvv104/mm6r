#include "mm6r/app/character_window.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

namespace mm6r::app {

namespace {

// The frame of the original that the window is laid out in.
constexpr Vec2 kFrame{640.0f, 480.0f};

// The pages, in the order of the window's buttons, and after them a
// shop's Services (the bag with the shop's buttons), which they do not turn to.
constexpr std::array<std::string_view, 5> kPages = {"stats", "skills", "inventory", "awards", "services"};
constexpr std::size_t kTurnedPages = 4;

// The lines of the awards page: its labels showing award.<n>.
std::size_t awardLines(const ui::Node& node) {
    std::size_t lines = node.text.starts_with("{award.") ? 1 : 0;
    for (const auto& child : node.children) {
        lines += awardLines(child);
    }
    return lines;
}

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
    // Across the whole screen at the original's scale of its height (the
    // pages stretch to its width, 06).
    const float scale = screen.y / kFrame.y;
    const Vec2 size = screen;
    const Vec2 position(0.0f);
    m_position = position;
    m_scale = scale;
    // The awards from the first shown on: award.<n> is awards.<top + n>.
    m_awardsCount = static_cast<std::size_t>(std::atoi(bindings("awards.count").value_or("0").c_str()));
    m_awardLines = awardLines(m_pages[m_page].second);
    const ui::Bindings shown = [&bindings,
                                top = m_awardsTop](std::string_view path) -> std::optional<std::string> {
        constexpr std::string_view kAward = "award.";
        if (path.starts_with(kAward)) {
            // award.<n> and award.<n>.<field> stand for those of awards.<top + n>.
            const auto rest = path.substr(kAward.size());
            const auto dot = rest.find('.');
            const auto line = static_cast<std::size_t>(std::atoi(std::string(rest.substr(0, dot)).c_str()));
            const auto field = dot == std::string_view::npos ? std::string_view{} : rest.substr(dot);
            return bindings(std::format("awards.{}{}", top + line, field));
        }
        return bindings(path);
    };
    m_placed = ui::arrange(m_pages[m_page].second, position, size, scale, shown);
    m_painter.draw(canvas, m_placed, scale, m_strings, shown);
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
    const auto found =
        std::ranges::find_if(m_placed, [](const ui::Placed& p) { return p.node->id == "dollPanel"; });
    if (found == m_placed.end()) {
        return std::nullopt;
    }
    const auto end = found->position + found->size;
    if (point.x < found->position.x || point.y < found->position.y || point.x >= end.x || point.y >= end.y) {
        return std::nullopt;
    }
    return found->node->origin + ((point - found->position) / m_scale);
}

void CharacterWindow::nextPage() noexcept {
    if (m_page < kTurnedPages) {
        m_page = (m_page + 1) % kTurnedPages;
        m_placed.clear();
    }
}

bool CharacterWindow::command(std::string_view command) {
    if (command == "awards.up") {
        m_awardsTop = m_awardsTop > 0 ? m_awardsTop - 1 : 0;
        return true;
    }
    if (command == "awards.down") {
        if (m_awardsTop + m_awardLines < m_awardsCount) {
            ++m_awardsTop;
        }
        return true;
    }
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
