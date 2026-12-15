#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/map_stats.h"
#include "mm6r/rules/item_generation.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// How the monsters come at a map's spawn points the first time it is made
// (08): facts of the exe (ADR-0013), the `spawn` object of a rules file such
// as rules/mm6.json.
//
// A point's index picks one of the map's three monsters of MapStats.txt:
// below `fixedFrom` (1 to 3) its first, second or third, as many as a roll
// from its least to its most, each its own variant; from `fixedFrom` on,
// each run of three again the three monsters, one of them, its variant the
// next of `letters` (4 to 6 the first letter, 7 to 9 the second...); past
// the last letter nothing. A variant is a roll of a hundred against
// `variants` of the monster's difficulty (the first row difficulty 1,
// `variants` as long as the most difficulty; higher is the last): below the
// first percent the first letter, below both the second, else the third.
// Difficulty 0 takes the picture's name as it is. The first monster stands
// on the point, each other at `ringIndoors` or `ringOutdoors` from it in a
// direction rolled of `angleUnits`; indoors a place in another sector, or
// whose floor is more than `floorReach` from the point's height, is the
// point itself. A map never holds more than `most` monsters: a point that
// would pass it makes none.
//
// The points of items (World::spawnItems) make their items of the kinds
// numbered `itemKinds`, the first to the last (ShopRules::itemKinds), each
// as likely; none when the first is past the last.
struct SpawnRules {
    int fixedFrom = 1;
    std::string letters;
    std::vector<std::array<int, 2>> variants;
    int ringIndoors = 0;
    int ringOutdoors = 0;
    int angleUnits = 1;
    int floorReach = 0;
    std::size_t most = 0;
    std::array<int, 2> itemKinds{0, -1};
};

// The `spawn` object of `json`; the defaults when there is none.
[[nodiscard]] core::Result<SpawnRules> parseSpawnRules(std::string_view json, std::string_view source);

// The names (as dmonlist.bin names its monsters) of the monsters a spawn
// point of index `index` makes on `map`; none for an index that names no
// monster. With `many` more than 0, so many of them (SummonMonsters).
[[nodiscard]] std::vector<std::string> spawnNames(const SpawnRules& rules, const data::MapStats::Map& map,
                                                  int index, const Random& random, int many = 0);

} // namespace mm6r::rules
