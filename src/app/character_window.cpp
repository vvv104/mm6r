#include "mm6r/app/character_window.h"

#include "mm6r/app/screen.h"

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

// The pages in the order of the window's buttons; ours, the modifiers, second.
constexpr std::array<std::string_view, 5> kPages = {"stats", "modifiers", "skills", "inventory", "awards"};

// The lines of a page's list: the most n + 1 of its labels showing
// <line>.<n> or <line>.<n>.<field> (a line may have labels of several fields).
std::size_t listLines(const ui::Node& node, std::string_view line) {
    std::size_t lines = 0;
    if (const auto prefix = std::format("{{{}.", line); node.text.starts_with(prefix)) {
        const auto n = static_cast<std::size_t>(std::atoi(node.text.c_str() + prefix.size()));
        lines = n + 1;
    }
    for (const auto& child : node.children) {
        lines = std::max(lines, listLines(child, line));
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
    // pages stretch to its width, 06), smaller when the page would not go
    // into a narrow screen's width (4:3).
    const float scale = fitScale(screen, widestChild(m_pages[m_page].second));
    const Vec2 size = screen;
    const Vec2 position(0.0f);
    m_position = position;
    m_scale = scale;
    // The lists from the first line shown on: award.<n> is awards.<top + n>.
    for (auto& list : m_lists) {
        list.count = static_cast<std::size_t>(
            std::atoi(bindings(std::format("{}.count", list.all)).value_or("0").c_str()));
        list.lines = listLines(m_pages[m_page].second, list.line);
    }
    const ui::Bindings shown = [&bindings,
                                &lists = m_lists](std::string_view path) -> std::optional<std::string> {
        for (const auto& list : lists) {
            if (path.size() > list.line.size() && path.starts_with(list.line) &&
                path[list.line.size()] == '.') {
                // <line>.<n> and <line>.<n>.<field> stand for those of <all>.<top + n>.
                const auto rest = path.substr(list.line.size() + 1);
                const auto dot = rest.find('.');
                const auto line =
                    static_cast<std::size_t>(std::atoi(std::string(rest.substr(0, dot)).c_str()));
                const auto field = dot == std::string_view::npos ? std::string_view{} : rest.substr(dot);
                return bindings(std::format("{}.{}{}", list.all, list.top + line, field));
            }
        }
        return bindings(path);
    };
    m_placed = ui::arrange(m_pages[m_page].second, position, size, scale, shown);
    m_painter.draw(canvas, m_placed, scale, m_strings, shown);
}

float widestChild(const ui::Node& root) {
    float widest = 0.0f;
    for (const auto& child : root.children) {
        widest = std::max(widest, child.size.x);
    }
    return widest;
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
    m_page = (m_page + 1) % m_pages.size();
    m_placed.clear();
}

bool CharacterWindow::command(std::string_view command) {
    for (auto& list : m_lists) {
        if (command == std::format("{}.up", list.scroll)) {
            list.top = list.top > 0 ? list.top - 1 : 0;
            return true;
        }
        if (command == std::format("{}.down", list.scroll)) {
            if (list.top + list.lines < list.count) {
                ++list.top;
            }
            return true;
        }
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
