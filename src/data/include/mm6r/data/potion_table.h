#pragma once

#include "mm6r/data/tab_table.h"

#include <map>
#include <optional>
#include <utility>

namespace mm6r::data {

// What mixing potions makes (USEITEMS.TXT): a row for each herb, bottle and
// potion by its number in ITEMS.TXT (the first column), a column for each
// below its number in the header; in a cell the number of the potion made,
// "E1" to "E4" a mix gone wrong, "no" nothing.
class PotionTable {
public:
    struct Mix {
        int item = 0;   // the potion made; 0 for a mishap
        int mishap = 0; // 1 to 4; 0 none
    };

    static PotionTable parse(const TabTable& table);

    // `held` poured into `target`; nullopt: they do not mix.
    [[nodiscard]] std::optional<Mix> mix(int held, int target) const;
    [[nodiscard]] std::size_t size() const noexcept { return m_mixes.size(); }

private:
    std::map<std::pair<int, int>, Mix> m_mixes;
};

} // namespace mm6r::data
