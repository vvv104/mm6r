#pragma once

#include "mm6r/core/types.h"
#include "mm6r/rules/exploration.h"

#include <cstdint>
#include <vector>

namespace mm6r::game {

// What the party has seen of an outdoor map (rules/exploration.h, 08): its
// grid of cells, rows from the north, columns from the west, each unseen,
// seen in part or fully.
class ExploredMap {
public:
    enum class Seen : std::uint8_t { No, Partly, Fully };

    ExploredMap() = default;
    // A grid of `cells` x `cells`, nothing seen.
    explicit ExploredMap(int cells);
    // A save's grids (data::DdmExploration): `cells` x `cells` each, row by
    // row, the cells seen fully and the cells seen at all; a cell seen fully
    // is seen. Nothing seen where a grid is not of that size.
    [[nodiscard]] static ExploredMap fromGrids(int cells, const std::vector<bool>& full,
                                               const std::vector<bool>& partial);

    // The grids fromGrids() takes: the cells seen fully, or those seen at all.
    [[nodiscard]] std::vector<bool> grid(Seen least) const;

    [[nodiscard]] int cells() const noexcept { return m_cells; }
    // The cell at `column`, `row`; unseen outside the grid.
    [[nodiscard]] Seen at(int column, int row) const noexcept;

    // The cell the party at `position` is in (it may be outside the grid).
    [[nodiscard]] static IVec2 cellOf(Vec3 position, const rules::Exploration& rules) noexcept;

    // Sees what the party at `position` sees (the grid made anew, unseen, if
    // it is not of the rules' size); returns whether a cell was seen anew.
    bool see(Vec3 position, const rules::Exploration& rules);

    // Counts the cells seen anew (what draws the map redraws when it changes).
    [[nodiscard]] std::uint32_t changes() const noexcept { return m_changes; }

private:
    int m_cells = 0;
    std::vector<Seen> m_seen;
    std::uint32_t m_changes = 0;
};

} // namespace mm6r::game
