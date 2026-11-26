#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"

#include <array>
#include <cstdint>

namespace mm6r::data {
struct SavedParty;
} // namespace mm6r::data

namespace mm6r::rules {
struct CharacterRules;
} // namespace mm6r::rules

namespace mm6r::game {

// The party (08): its four characters and what they share.
struct Party {
    std::array<rules::Character, 4> characters{};
    std::int64_t gold = 0;
    std::int64_t bankGold = 0;
    std::int32_t food = 0;
    std::int32_t reputation = 0; // as a save keeps it (data::SavedParty)
    std::array<std::uint8_t, 30> artifactsFound{};
};

// The party of a save of the original (party.bin, 03), under `rules`.
[[nodiscard]] core::Result<Party> importParty(const data::SavedParty& saved,
                                              const rules::CharacterRules& rules);

} // namespace mm6r::game
