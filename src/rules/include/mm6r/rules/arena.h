#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/random.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

// The Arena (08; read from the exe, FUN_004a3350 and FUN_004a37c0): the
// `arena` object of a rules file. One fight a visit, of the level picked,
// against monsters as strong as the party.
struct ArenaRules {
    struct Level {
        std::size_t text = 0; // GLOBAL.TXT: its name
        // The levels of its monsters, in the level of the party's highest.
        double weakest = 0.0;
        double strongest = 0.0;
        std::array<int, 2> monsters{}; // how many, from and to
        int goldPerLevel = 0;          // of the party's highest
        std::size_t award = 0;         // Awards.txt: how many were won
    };
    std::string map;
    std::uint32_t topic = 0;                // npctopic.txt: the Arena Master's
    std::size_t welcomeText = 0;            // GLOBAL.TXT: before a fight
    std::size_t startText = 0;              // as it begins
    std::size_t notYetText = 0;             // some monsters live
    std::size_t wonText = 0;                // with the gold
    std::size_t doneText = 0;               // one is won already this visit
    int kinds = 0;                          // MONSTERS.TXT: one of the kinds 1 to this
    std::size_t mostKinds = 0;              // in one fight
    int mostLevel = 0;                      // a monster's, however high the party's
    std::array<int, 4> party{};             // where it is put: x, y, z, yaw of 2048 a turn
    int floor = 0;                          // the monsters' z
    std::vector<std::array<int, 2>> places; // theirs, the first first
    std::vector<Level> levels;
};
inline constexpr std::size_t kArenaLevels = 4;

[[nodiscard]] core::Result<ArenaRules> parseArena(std::string_view json, std::string_view source);

// The least and the highest level of the monsters of a fight.
[[nodiscard]] std::pair<int, int> arenaMonsterLevels(const ArenaRules& rules, const ArenaRules::Level& level,
                                                     int partyLevel);

// The kinds of the monsters of a fight, one for each, for a party whose
// highest level is `partyLevel`: a few of those of the right level (the same
// may be picked twice), then each one of these. `levels` is of the kinds
// from 1 on. Empty when there are none of that level.
[[nodiscard]] std::vector<int> arenaMonsters(const ArenaRules& rules, const ArenaRules::Level& level,
                                             int partyLevel, std::span<const int> levels,
                                             const Random& random);

} // namespace mm6r::rules
