#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// How monsters act and move (08): facts of the exe (ADR-0013), the
// `monsterActs` object of a rules file such as rules/mm6.json. Times are in
// ticks, 128 to a second; distances in map units.
//
// Each step the exe moves at most `nearMost` monsters as near the party:
// the nearest whose distance less their radius is below `nearOutdoors`
// (outdoors) or `nearIndoors` (indoors, those seen from the party or seen
// before, and those in the party's sector). The dead, the dying and the
// removed are never near.
//
// A monster away from the party, its action over, is dead if it was dying;
// otherwise it turns to face the party and either stands for `stand` ticks
// or, `fidgetPercent` times in a hundred, fidgets for as long as its fidget
// animation lasts.
//
// A monster near the party, its action over, wanders as far as
// `wanderRadius` of its Move (MONSTERS.TXT: short, medium, long, -, free;
// 0 for a kind that does not wander): `pausePercent` times in a hundred it
// stands still for `pause` ticks and a roll below `pauseSpread` more, not
// turning; else it walks off towards its start, turned by a roll below
// `turnSpread` (of 2048 to a turn) less half of it, for its distance from
// the start plus a roll of sixteenths of its radius, `walkTicks` ticks for
// each unit over its speed. A monster that walks into the party stands
// facing it for `bump` ticks; one that walks into another, facing that one.
//
// Outdoors a monster that does not fly, on the terrain, does not walk from
// a land tile onto water, nor one of `waterKinds` (MONSTERS.TXT numbers)
// from water onto land: it stays, turns by -`shoreTurn` (of 2048) and runs
// for `shoreFlee` ticks.
//
// A walking monster goes at its speed (MONSTERS.TXT), at most `fastest`
// units a second. A walking monster's animation runs on the map's time,
// `walkOffset` ticks further for each next monster; the others' from the
// start of their action.
struct MonsterActRules {
    std::int32_t stand = 0;
    int fidgetPercent = 0;
    std::int32_t walkOffset = 0;
    std::size_t nearMost = 0;
    float nearOutdoors = 0.0f;
    float nearIndoors = 0.0f;
    std::array<float, 5> wanderRadius{};
    int pausePercent = 0;
    std::int32_t pause = 0;
    std::int32_t pauseSpread = 1;
    int turnSpread = 1;
    std::int32_t walkTicks = 0;
    std::int32_t bump = 0;
    float fastest = 0.0f;
    std::vector<int> waterKinds;
    int shoreTurn = 0;
    std::int32_t shoreFlee = 0;
};

// The `monsterActs` object of `json`; the defaults when there is none.
[[nodiscard]] core::Result<MonsterActRules> parseMonsterActs(std::string_view json, std::string_view source);

} // namespace mm6r::rules
