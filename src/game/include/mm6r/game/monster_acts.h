#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/rules/item_generation.h"
#include "mm6r/rules/monster_acts.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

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
// it lasts (128 ticks to a second); whether it has been near the party
// (the exe's flag: indoors such a one is near again without being seen).
struct MonsterAct {
    MonsterState state = MonsterState::Standing;
    std::int32_t ticks = 0;
    std::int32_t length = 0;
    bool woken = false;
};

// How long the animation of a pose lasts, in ticks.
using PoseLength = std::function<std::int32_t(data::MonsterPose)>;

// Moves on by `ticks` the action of a monster that is not near the party,
// as the exe does (rules::MonsterActRules): past its length the next.
// The dead and the removed stay. Returns whether the monster turns to face
// the party: it does as it begins to stand or to fidget.
bool actAway(MonsterAct& act, std::int32_t ticks, const rules::MonsterActRules& rules,
             const PoseLength& length, const rules::Random& random);

// The monsters the exe moves as near the party (rules::MonsterActRules):
// by `distances`, each monster's distance from the party less its radius
// (nullopt for one that cannot be near), the nearest below `reach`, then
// those of `also` (indoors, the monsters in the party's sector) not yet in,
// at most `most` in all; nearest first.
[[nodiscard]] std::vector<std::size_t> nearMonsters(std::span<const std::optional<float>> distances,
                                                    float reach, std::span<const std::size_t> also,
                                                    std::size_t most);

// Begins the next action of a monster near the party whose action is over,
// as the exe does (rules::MonsterActRules): a pause, or a walk away from
// its place, `toStart` the way to its start (x, y), within `radius` (0:
// it pauses) at `speed` units a second. Returns the way it turns to walk,
// of 2048 to a turn; nullopt when it pauses, keeping its way.
std::optional<int> wander(MonsterAct& act, Vec2 toStart, float radius, float speed,
                          const rules::MonsterActRules& rules, const rules::Random& random);

// A monster that walked into the party or another monster: it stops and
// stands facing it (Interacting) for rules.bump ticks.
void bump(MonsterAct& act, const rules::MonsterActRules& rules) noexcept;

// How fast a monster in `act` goes, units a second, its kind's `speed`
// that: walking that, twice pursuing or fleeing, at most rules.fastest; 0
// in a pose that does not walk.
[[nodiscard]] float pace(const MonsterAct& act, float speed, const rules::MonsterActRules& rules) noexcept;

// The time into its pose's animation monster number `index` in `act` is
// drawn at, in ticks: a walking one's the map's `mapTicks` plus
// rules.walkOffset for each monster before it, the others' their action's.
[[nodiscard]] std::int64_t poseTicks(const MonsterAct& act, std::int64_t mapTicks, std::size_t index,
                                     const rules::MonsterActRules& rules) noexcept;

} // namespace mm6r::game
