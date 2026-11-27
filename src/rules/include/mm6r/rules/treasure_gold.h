#pragma once

#include "mm6r/core/result.h"

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// The gold of the treasure levels (08): facts of the exe (ADR-0013), the
// `treasureGold` array of a rules file such as rules/mm6.json. A treasure of
// a level is from `least` to `most` gold, lying as the item `item` (a pile of
// ITEMS.TXT: small, middling, large); the first level first.
struct TreasureGold {
    struct Level {
        int least = 0;
        int most = 0;
        std::uint32_t item = 0;
    };
    std::vector<Level> levels;
};

[[nodiscard]] core::Result<TreasureGold> parseTreasureGold(std::string_view json, std::string_view source);

// The pile `gold` lies as: the item of the highest level whose least it
// reaches, of the first below the least of all; nullopt for none.
[[nodiscard]] std::optional<std::uint32_t> goldPile(const TreasureGold& rules, std::int64_t gold);

} // namespace mm6r::rules
