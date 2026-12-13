#include "mm6r/game/exploration.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace mm6r::game {

ExploredMap::ExploredMap(int cells)
    : m_cells(std::max(cells, 0)),
      m_seen(static_cast<std::size_t>(m_cells) * static_cast<std::size_t>(m_cells)) {}

ExploredMap ExploredMap::fromGrids(int cells, const std::vector<bool>& full,
                                   const std::vector<bool>& partial) {
    ExploredMap map(cells);
    if (full.size() != map.m_seen.size() || partial.size() != map.m_seen.size()) {
        return map;
    }
    for (std::size_t i = 0; i < map.m_seen.size(); ++i) {
        if (full[i]) {
            map.m_seen[i] = Seen::Fully;
        } else if (partial[i]) {
            map.m_seen[i] = Seen::Partly;
        }
    }
    return map;
}

std::vector<bool> ExploredMap::grid(Seen least) const {
    std::vector<bool> cells(m_seen.size());
    for (std::size_t i = 0; i < m_seen.size(); ++i) {
        cells[i] = m_seen[i] >= least;
    }
    return cells;
}

ExploredMap::Seen ExploredMap::at(int column, int row) const noexcept {
    if (column < 0 || row < 0 || column >= m_cells || row >= m_cells) {
        return Seen::No;
    }
    return m_seen[(static_cast<std::size_t>(row) * static_cast<std::size_t>(m_cells)) +
                  static_cast<std::size_t>(column)];
}

IVec2 ExploredMap::cellOf(Vec3 position, const rules::Exploration& rules) noexcept {
    const int half = rules.cells / 2;
    return {half + static_cast<int>(std::floor(position.x / rules.cell)),
            half - static_cast<int>(std::floor(position.y / rules.cell))};
}

bool ExploredMap::see(Vec3 position, const rules::Exploration& rules) {
    if (m_cells != rules.cells) {
        *this = ExploredMap(rules.cells);
    }
    const IVec2 cell = cellOf(position, rules);
    bool changed = false;
    // Partly first, then fully over it: a cell seen fully stays so.
    for (const auto& [reach, seen] :
         {std::pair{rules.partial, Seen::Partly}, std::pair{rules.full, Seen::Fully}}) {
        for (int dy = reach.from; dy <= reach.to; ++dy) {
            for (int dx = reach.from; dx <= reach.to; ++dx) {
                const int column = cell.x + dx;
                const int row = cell.y + dy;
                if ((dx * dx) + (dy * dy) > reach.radiusSquared || column < 0 || row < 0 ||
                    column >= m_cells || row >= m_cells) {
                    continue;
                }
                auto& at = m_seen[(static_cast<std::size_t>(row) * static_cast<std::size_t>(m_cells)) +
                                  static_cast<std::size_t>(column)];
                if (at < seen) {
                    at = seen;
                    changed = true;
                }
            }
        }
    }
    if (changed) {
        ++m_changes;
    }
    return changed;
}

} // namespace mm6r::game
