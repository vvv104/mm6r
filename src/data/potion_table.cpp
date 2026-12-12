#include "mm6r/data/potion_table.h"

#include <cstddef>
#include <vector>

namespace mm6r::data {

PotionTable PotionTable::parse(const TabTable& table) {
    PotionTable out;
    // The header: the row whose first cell is no number but which has
    // numbers further on. The notes above it have none.
    std::vector<std::pair<std::size_t, int>> columns;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const auto row = cellNumber(table.cell(r, 0));
        if (columns.empty()) {
            for (std::size_t c = 1; !row && c < table.row(r).size(); ++c) {
                if (const auto number = cellNumber(table.cell(r, c))) {
                    columns.emplace_back(c, *number);
                }
            }
            continue;
        }
        if (!row) {
            continue;
        }
        for (const auto& [c, target] : columns) {
            const auto cell = table.cell(r, c);
            if (const auto made = cellNumber(cell)) {
                out.m_mixes[{*row, target}] = {.item = *made, .mishap = 0};
            } else if (cell.size() == 2 && cell[0] == 'E' && cell[1] >= '1' && cell[1] <= '4') {
                out.m_mixes[{*row, target}] = {.item = 0, .mishap = cell[1] - '0'};
            }
        }
    }
    return out;
}

std::optional<PotionTable::Mix> PotionTable::mix(int held, int target) const {
    const auto found = m_mixes.find({held, target});
    return found != m_mixes.end() ? std::optional(found->second) : std::nullopt;
}

} // namespace mm6r::data
