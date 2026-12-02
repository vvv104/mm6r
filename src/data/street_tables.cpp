#include "mm6r/data/street_tables.h"

#include <algorithm>
#include <array>

namespace mm6r::data {

namespace {

// A cell without the quotes a spreadsheet put round it.
std::string unquoted(std::string_view cell) {
    if (cell.size() >= 2 && cell.front() == '"' && cell.back() == '"') {
        cell = cell.substr(1, cell.size() - 2);
    }
    return std::string(cell);
}

// Whether `word` is one of the words of `text`, between spaces.
bool hasWord(std::string_view text, std::string_view word) {
    while (!text.empty()) {
        const auto space = text.find(' ');
        if (text.substr(0, space) == word) {
            return true;
        }
        text = space == std::string_view::npos ? std::string_view() : text.substr(space + 1);
    }
    return false;
}

constexpr std::size_t kFirstColumn = 2; // after the number and the notes

} // namespace

NpcNames NpcNames::parse(const TabTable& table) {
    constexpr std::size_t kMostRows = 540;
    NpcNames names;
    bool womenEnded = false;
    for (std::size_t r = 1; r < table.rowCount() && r <= kMostRows; ++r) {
        const auto man = table.cell(r, 0);
        const auto woman = table.cell(r, 1);
        if (!man.empty()) {
            names.m_men.emplace_back(man);
        }
        womenEnded = womenEnded || woman.empty();
        if (!womenEnded) {
            names.m_women.emplace_back(woman);
        }
    }
    return names;
}

std::span<const std::string> NpcNames::of(int sex) const noexcept {
    return sex == 0 ? std::span<const std::string>(m_men) : std::span<const std::string>(m_women);
}

NpcGreetings NpcGreetings::parse(const TabTable& table) {
    constexpr std::array<std::string_view, 3> kWays = {"Beg", "Bribe", "Threat"};
    NpcGreetings out;
    out.m_ways.resize(kWays.size());
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const auto& row = table.row(r);
        const auto first = table.cell(r, 0);
        std::vector<std::string> cells;
        for (std::size_t c = kFirstColumn; c < row.size(); ++c) {
            cells.push_back(unquoted(row[c]));
        }
        if (r == 0) {
            out.m_headings = std::move(cells);
            continue;
        }
        if (const auto way = static_cast<std::size_t>(
                std::ranges::distance(kWays.begin(), std::ranges::find(kWays, first)));
            way < kWays.size()) {
            auto& flags = out.m_ways[way];
            for (const auto& cell : cells) {
                flags.push_back(cellNumber(cell).value_or(0) != 0);
            }
            continue;
        }
        if (const auto number = cellNumber(first)) {
            out.m_messages.emplace_back(*number, std::move(cells));
        }
    }
    return out;
}

std::optional<std::size_t> NpcGreetings::column(std::string_view personality) const {
    for (std::size_t c = 0; c < m_headings.size(); ++c) {
        if (!personality.empty() && hasWord(m_headings[c], personality)) {
            return c;
        }
    }
    return std::nullopt;
}

std::string NpcGreetings::message(int number, std::size_t column) const {
    for (const auto& [row, cells] : m_messages) {
        if (row == number) {
            return column < cells.size() ? cells[column] : std::string();
        }
    }
    return {};
}

bool NpcGreetings::allows(Way way, std::size_t column) const {
    const auto& flags = m_ways[static_cast<std::size_t>(way)];
    return column < flags.size() && flags[column];
}

NpcNews NpcNews::parse(const TabTable& table) {
    constexpr std::size_t kHeaderRows = 2;
    NpcNews news;
    for (std::size_t r = kHeaderRows; r < table.rowCount(); ++r) {
        const auto map = cellNumber(table.cell(r, 1));
        if (!cellNumber(table.cell(r, 0)) || !map) {
            continue;
        }
        news.m_items.push_back(
            {.map = *map, .topic = unquoted(table.cell(r, 2)), .text = unquoted(table.cell(r, 3))});
    }
    return news;
}

std::vector<const NewsItem*> NpcNews::of(int map) const {
    std::vector<const NewsItem*> told;
    for (const auto& item : m_items) {
        if (item.map == map) {
            told.push_back(&item);
        }
    }
    return told;
}

} // namespace mm6r::data
