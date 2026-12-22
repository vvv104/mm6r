#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/monster_table.h"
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
    SecondShot = 12, // shooting its second attack's missile
    Casting = 13,    // casting its spell
    Summoned = 16,
};

// The pose a monster in `state` is drawn in (read from the exe); nullopt for
// one removed, which is not drawn.
[[nodiscard]] std::optional<data::MonsterPose> poseOf(MonsterState state) noexcept;

// A monster's action: its state, the ticks it has been in it and how long
// it lasts (128 ticks to a second); whether it has been near the party
// (the exe's flag: indoors such a one is near again without being seen);
// the ticks before it can attack again.
struct MonsterAct {
    MonsterState state = MonsterState::Standing;
    std::int32_t ticks = 0;
    std::int32_t length = 0;
    bool woken = false;
    std::int32_t recovery = 0;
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

// A monster walking from `from` to `to` (its `radius`) into `others`
// (where each stands, its radius) nearer `party` (x, y) than it, as the
// user's design has it (rules::MonsterActRules::shove): it goes `shove` of
// the way, and each it overlaps there is shoved on, straight away from it,
// till they touch. Where it goes, and where each other then is (as it was
// if not overlapped); nullopt if one is not nearer the party (without
// `party`, whichever way it goes).
struct Body {
    Vec3 at{0.0f};
    float radius = 0.0f;
};
struct Shove {
    Vec3 to{0.0f};
    std::vector<Vec3> others;
};
[[nodiscard]] std::optional<Shove> shoveOn(Vec3 from, Vec3 to, float radius, std::span<const Body> others,
                                           std::optional<Vec2> party, float shove);

// How fast a monster in `act` goes, units a second, its kind's `speed`
// that: walking that, twice pursuing or fleeing, at most rules.fastest; 0
// in a pose that does not walk.
[[nodiscard]] float pace(const MonsterAct& act, float speed, const rules::MonsterActRules& rules) noexcept;

// A monster's hostility after the party has come `distance` near it (less
// its radius), as the exe (rules.anger): a lower hostility becomes
// rules.hostile within its reach; `inTurns`, in the turn-based mode, only 1
// does, 2 and 3 stay (read from the exe).
[[nodiscard]] std::uint8_t angered(std::uint8_t hostility, float distance,
                                   const rules::MonsterActRules& rules, bool inTurns = false) noexcept;

// Whether a hostile monster in `act`, `distance` from the party less its
// radius, acts at once rather than at the end of its action: as the exe,
// one that can attack again, within rules.meleeReach, standing, walking or
// fidgeting.
[[nodiscard]] bool readyToStrike(const MonsterAct& act, float distance,
                                 const rules::MonsterActRules& rules) noexcept;

// Which attack a monster makes (MONSTERS.TXT): its first, its second or
// its spell.
enum class Attack : std::uint8_t { First, Second, Spell };
// The state of a monster launching the missile of an attack.
[[nodiscard]] MonsterState shotOf(Attack attack) noexcept;

// Picks a monster's attack as the exe: the spell `spellPercent` times in a
// hundred, else the second `secondPercent` times, else the first.
[[nodiscard]] Attack chooseAttack(int spellPercent, int secondPercent, const rules::Random& random);

// The object (dobjlist.bin id) a monster of `kind` (dmonlist.bin's number)
// flies at the party making `attack` (rules::MissileRules, read from the
// exe): its missile's word in the attack's own list, or the first word of
// its spell (the letter case aside); nullopt when the word is not there,
// and then the monster strikes hand to hand ("Pois" of a second attack) or
// casts nothing that flies.
[[nodiscard]] std::optional<std::uint16_t> missileOf(Attack attack, const data::MonsterKind& kind, int number,
                                                     const rules::MissileRules& rules);

// The number of the spell of a monster of `kind` (the first word of its
// MONSTERS.TXT spell, rules::MissileRules::spellWords); 0 for none known.
[[nodiscard]] int monsterSpell(const data::MonsterKind& kind, const rules::MissileRules& rules);

// The party as a hostile monster sees it: the way from the monster to it
// (x, y), how far it is less the monster's radius, whether nothing stands
// between them.
struct Foe {
    Vec2 offset{0.0f};
    float distance = 0.0f;
    bool seen = true;
};

// Whether a hostile monster of `kind` left `hitPoints` runs for its wounds
// (read from the exe; rules.fleeWounded), and begins to run from the party
// (rules.fleeTurn): the way it turns.
[[nodiscard]] bool fleesWounded(const data::MonsterKind& kind, int hitPoints,
                                const rules::MonsterActRules& rules);
int flee(MonsterAct& act, const Foe& foe, float speed, const rules::MonsterActRules& rules,
         const rules::Random& random);

// A hostile monster's means: its speed and recovery (MONSTERS.TXT), whether
// the chosen attack is shot or cast, the length of its attack pose in
// ticks, and which way it circles the party (the exe: by its number).
struct Fighter {
    float speed = 0.0f;
    std::int32_t recovery = 0;
    bool ranged = false;
    std::int32_t strike = 0;
    bool leftward = false;
};

// Begins the next action of a hostile monster within rules.attackReach of
// the party, as the exe: one attacking hand to hand closes in (straight
// within rules.closeReach, else zigzagging), then strikes, waiting out its
// recovery facing the party; one that shoots or casts does so, circling
// the party while it recovers. `inTurns`, in the turn-based mode, there is
// no dodging the party's missiles, which fly while the monsters stand: one
// hand to hand comes straight on from afar too, one that shoots stands
// facing the party while it recovers (the user's design). Returns the way
// it turns, of 2048 to a turn; nullopt to keep its way.
std::optional<int> fight(MonsterAct& act, const Foe& foe, Attack attack, const Fighter& fighter,
                         const rules::MonsterActRules& rules, const rules::Random& random,
                         bool inTurns = false);

// The time into its pose's animation monster number `index` in `act` is
// drawn at, in ticks: a walking one's the map's `mapTicks` plus
// rules.walkOffset for each monster before it, the others' their action's.
[[nodiscard]] std::int64_t poseTicks(const MonsterAct& act, std::int64_t mapTicks, std::size_t index,
                                     const rules::MonsterActRules& rules) noexcept;

} // namespace mm6r::game
