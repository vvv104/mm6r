#pragma once

#include "mm6r/core/result.h"

#include <cstdint>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// What the card of a monster (a right click held on it, 06) shows: facts of
// the exe (ADR-0013), the `monsterCard` object of a rules file such as
// rules/mm6.json.
//
// Its picture stands lifted by `familyLift` of its family (each
// `kindsPerFamily` kinds of dmonlist.bin from the first), in the original's
// pixels. It moves: first it fidgets for `firstFidget` ticks (1/128 s) and
// a roll under `firstFidgetSpread`; after a fidget or an attack it stands
// for `stand` and a roll under `standSpread`; after standing it attacks
// `attackPercent` times in a hundred, else fidgets, for its animation. Its
// hit points show while the party carries the item `hitPointsItem`.
struct MonsterCardRules {
    int kindsPerFamily = 1;
    std::vector<int> familyLift;
    std::int32_t hitPointsItem = 0;
    int firstFidget = 0;
    int firstFidgetSpread = 1;
    int stand = 0;
    int standSpread = 1;
    int attackPercent = 0;

    // The lift of the picture of monster kind `kind` (1-based); 0 for one
    // past the table.
    [[nodiscard]] int liftOf(std::uint32_t kind) const;
};

// The `monsterCard` object of `json`; the defaults when there is none.
[[nodiscard]] core::Result<MonsterCardRules> parseMonsterCard(std::string_view json, std::string_view source);

} // namespace mm6r::rules
