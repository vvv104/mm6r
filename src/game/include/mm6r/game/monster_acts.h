#pragma once

#include "mm6r/data/object_lists.h"
#include "mm6r/rules/item_generation.h"
#include "mm6r/rules/monster_acts.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>

namespace mm6r::game {

// What a monster is doing: the exe's states of an actor (08), by number.
enum class MonsterState : std::uint8_t {
    Standing = 0,
    Tethered = 1,
    MeleeAttack = 2,
    RangedAttack = 3,
    Dying = 4,
    Dead = 5,
    Pursuing = 6,
    Fleeing = 7,
    Stunned = 8,
    Fidgeting = 9,
    Interacting = 10,
    Removed = 11,
    FirstSpell = 12,
    SecondSpell = 13,
    Summoned = 16,
};

// The pose a monster in `state` is drawn in (read from the exe); nullopt for
// one removed, which is not drawn.
[[nodiscard]] std::optional<data::MonsterPose> poseOf(MonsterState state) noexcept;

// A monster's action: its state, the ticks it has been in it and how long
// it lasts (128 ticks to a second).
struct MonsterAct {
    MonsterState state = MonsterState::Standing;
    std::int32_t ticks = 0;
    std::int32_t length = 0;
};

// How long the animation of a pose lasts, in ticks.
using PoseLength = std::function<std::int32_t(data::MonsterPose)>;

// Moves on by `ticks` the action of a monster that is not near the party,
// as the exe does (rules::MonsterActRules): past its length the next.
// The dead and the removed stay. Returns whether the monster turns to face
// the party: it does as it begins to stand or to fidget.
bool actAway(MonsterAct& act, std::int32_t ticks, const rules::MonsterActRules& rules,
             const PoseLength& length, const rules::Random& random);

// The time into its pose's animation monster number `index` in `act` is
// drawn at, in ticks: a walking one's the map's `mapTicks` plus
// rules.walkOffset for each monster before it, the others' their action's.
[[nodiscard]] std::int64_t poseTicks(const MonsterAct& act, std::int64_t mapTicks, std::size_t index,
                                     const rules::MonsterActRules& rules) noexcept;

} // namespace mm6r::game
