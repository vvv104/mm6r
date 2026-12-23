#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/random.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// What a weapon does to the monster it hurts beside its own damage (ITEMS.TXT's
// and SPCITEMS.TXT's powers; how, read from the exe): `least` to `most` more of
// `element` ("cold", "electricity", "fire", "poison"), less the monster's
// `resistance` to it (of MonsterKind::resistances; the user's decision, the
// exe's is not resisted); or, with `drains`, its striker heals by a part of
// the damage; or, with `force`, it pushes harder (CombatRules::Push).
struct WeaponPower {
    std::string element{};
    int least = 0;
    int most = 0;
    std::size_t resistance = 0;
    bool drains = false;
    bool force = false;
};

// How a blow stuns a monster it harms: `percent` times in a hundred, its
// recovery longer by `recovery` (MONSTERS.TXT's units), pushed at `push`
// units a second (CombatRules::Stun).
struct WeaponStun {
    int percent = 0;
    int recovery = 0;
    float push = 0.0f;
};

// How the party fights (08), read from the exe: the `combat` object of a
// rules file such as rules/mm6.json. Times are in ticks, 128 a second.
struct CombatRules {
    // A monster nearer than `meleeReach` (less its radius) is struck hand to
    // hand; farther, shot at with a bow, or the blow falls on the air.
    float meleeReach = 0.0f;
    // A blow hits when random(armor class + `hitSpread` + attack ×
    // `attackTimes`) is at least armor class + `hitBase`.
    int hitBase = 0;
    int hitSpread = 0;
    int attackTimes = 0;
    // A shot's band is the low byte of its distance to its target as it left
    // (read from the exe): at those here the roll must reach that percent of
    // the armor class + `hitBase`.
    std::map<int, int> shotBands{};
    // A resistance: up to `halvings` times the damage is halved, each while
    // random(resistance + `resistBase`) is at least `resistBase`; at
    // `immune` and over (and "Imm") nothing gets through.
    int resistBase = 0;
    int immune = 0;
    int halvings = 0;
    // Recovery after a blow: the slowest weapon in hand by its ITEMS.TXT
    // skill (lower case; `unarmed` with none), plus the armor and the shield
    // worn by theirs, eased by the mastery of their skill (percent at Basic,
    // Expert, Master), less its skill's level for a weapon of
    // `quickerSkills` at Expert and over, less the Speed effect; at least
    // `leastRecovery`, × `recoveryScale` to ticks.
    std::map<std::string, int, std::less<>> recovery{};
    int unarmed = 0;
    std::array<int, 3> armorEase{};
    std::vector<std::string> quickerSkills{};
    int leastRecovery = 0;
    float recoveryScale = 0.0f;
    // A character with condition `missCondition` misses `missPercent` times
    // in a hundred, before anything else; with `weakCondition` its damage
    // is halved (indexes in CharacterRules::conditions; -1 none).
    int missCondition = -1;
    int missPercent = 0;
    int weakCondition = -1;
    // The skills whose weapons the left hand may hold, from which mastery (read
    // from the exe, FUN_00459ff0).
    std::map<std::string, Mastery> leftHand{};
    // A weapon of skill `tripleSkill` held at `tripleMastery` does `tripleTimes`
    // its damage as many times in a hundred as the skill's level (by its
    // description, the user's decision; the exe: 10).
    std::string tripleSkill{};
    Mastery tripleMastery = Mastery::None;
    int tripleTimes = 1;
    // A weapon of one of `skills` in the main hand held at `mastery` stuns as
    // many times in a hundred as the skill's level (by its description, the
    // user's decision; the exe has nothing of it), as the Stun of that level
    // does: the monster's recovery longer by `perLevel` × the level + `plus`,
    // and pushed at `push` units a second.
    struct Stun {
        std::vector<std::string> skills;
        Mastery mastery = Mastery::None;
        int perLevel = 0;
        int plus = 0;
        float push = 0.0f;
    };
    Stun stun{};
    // A monster's experience is shared by the characters with none of
    // `sharerBlockers` (condition indexes), each getting `learningBase` +
    // level × (mastery's number: 1 Basic, 2 Expert, 3 Master) percent more
    // with the skill `learningSkill`.
    std::vector<int> sharerBlockers{};
    std::string learningSkill{};
    int learningBase = 0;
    // A dead monster nearer than `searchReach` is searched: the gold of its
    // treasure, then the item it carries (MONSTERS.TXT's quest item), else
    // `chance` percent of the time a random item of its treasure's level and
    // kind (`treasureKinds`, its upper-case word to an item kind of the
    // events; any for another); after such an item the body stays
    // `bodyStays` times in a hundred, else it is gone.
    float searchReach = 0.0f;
    std::map<std::string, int, std::less<>> treasureKinds{};
    int bodyStays = 0;
    // A bow shoots `arrow` (a dobjlist.bin object) from `arrowHeight` of the
    // party's height above its feet at the point `aimHeight` of the
    // monster's height up from its feet (or straight ahead without one);
    // with `moreArrowsSkill` at `moreArrowsMastery` it shoots `moreArrows`,
    // each `arrowRise` above the one before.
    std::uint16_t arrow = 0;
    float arrowHeight = 0.0f;
    float aimHeight = 0.0f;
    float arrowRise = 0.0f;
    std::string moreArrowsSkill{};
    Mastery moreArrowsMastery = Mastery::None;
    int moreArrows = 1;
    // A weapon of `skill` in the main hand shoots `object` from `height` of
    // the party's height, near and far alike, its damage the weapon's, no
    // resistance against it; from Expert on the distance makes it no harder
    // to hit, at Master the skill's level adds to the roll (read from the exe).
    struct Blaster {
        std::string skill;
        std::uint16_t object = 0;
        float height = 0.0f;
    };
    Blaster blaster{};
    // The attack key strikes at the monster the pointer is on, else at the
    // nearest seen in the view no deeper than `aimReach`.
    float aimReach = 0.0f;
    // In free look the attack key aims at the cross, with a little help
    // (the user's design, game::chooseAim): a monster seen no farther from
    // it than `aimCone`, the nearest to it, held while no farther than
    // `aimHold` and no more than `aimMargin` farther than another; radians,
    // in the rules file degrees.
    float aimCone = 0.0f;
    float aimHold = 0.0f;
    float aimMargin = 0.0f;
    // How wide what the party sees is, against its height (the screen's
    // vertical field): the box, about the middle of the view, in which the
    // attack key and the spells find the monsters seen, whatever the
    // screen's proportions (no wider than the screen), so that every
    // monitor plays alike (the user's choice, 16:10; the original's screen
    // is 4:3).
    float sightAspect = 0.0f;
    // The party's arrows, spells and blasters aimed at a monster are led to
    // meet it as it goes when they leave, in real time (the user's design;
    // the exe aims at where it is). Without it, at where it is.
    bool leadShots = false;
    // The party's alarm (the gems at the faces, read from the exe,
    // FUN_00401000): a hostile monster standing nearer than `alarmClose`
    // (its distance less its radius) makes it red, nearer than `alarmNear`
    // yellow, none green. `alarmAtReach`: red too when the party can strike
    // one hand to hand (within `meleeReach`, as World::strikeMonster
    // measures it; the user's choice, not the exe's).
    float alarmNear = 0.0f;
    float alarmClose = 0.0f;
    bool alarmAtReach = false;
    // Who acts next when all those ready have acted this round: the one with
    // the highest bonus to this statistic (rules::nextToAct).
    Statistic nextTieBonus = Statistic::Might;
    // The powers of a weapon by its special bonus (SPCITEMS.TXT's number) and
    // by its number in ITEMS.TXT; one that drains heals its striker by
    // 1 / `drainPart` of the weapon's damage.
    std::map<int, WeaponPower> specialPowers{};
    std::map<int, WeaponPower> itemPowers{};
    // Whether an item is of those by its number in ITEMS.TXT or its special
    // bonus (SPCITEMS.TXT's number).
    struct Bearers {
        std::set<int> specials;
        std::set<int> items;
    };
    // A weapon against the monsters of these kinds (MONSTERS.TXT's numbers,
    // from first to last) does `slayTimes` its own damage, its dice and
    // bonus (read from the exe, FUN_0047e410 and FUN_0047ead0).
    struct Kinds {
        int first = 0;
        int last = 0;
    };
    std::map<int, Kinds> slaySpecials{};
    std::map<int, Kinds> slayItems{};
    int slayTimes = 1;
    // `swiftRecovery` less to recover after it (read from the exe).
    Bearers swift{};
    int swiftRecovery = 0;
    // Its arrow bursts where it strikes into `object`, a shot at every
    // monster within `radius` seen from `sight` up it, none at the party
    // (read from the exe).
    struct Explosion {
        Bearers bearers;
        std::uint16_t object = 0;
        float radius = 0.0f;
        float sight = 0.0f;
    };
    Explosion explosion{};
    int drainPart = 1;
    // What hurts a monster, a blow, a shot or a spell that flies, pushes it
    // (read from the exe; MonsterActRules::pushKept): at `speed` units a
    // second for each of `share` parts of its full hit points it took, at
    // most `most` of them. With a weapon of force, if it takes hold by
    // `forceResistance` as a spell's, at the most, its recovery longer by
    // `forceRecovery` (MONSTERS.TXT's units).
    struct Push {
        float speed = 0.0f;
        int share = 0;
        int most = 0;
        std::size_t forceResistance = 0;
        int forceRecovery = 0;
    };
    Push push{};
};

// The `combat` object of `json`, condition and skill keys by `characters`;
// the defaults when there is none.
[[nodiscard]] core::Result<CombatRules> parseCombat(std::string_view json, std::string_view source,
                                                    const CharacterRules& characters);

// Whether a blow of `attack` hits a monster of `armorClass` (read from the
// exe), with `bonus` added to the roll (a spell's missile's), a shot's
// `band` of CombatRules::shotBands.
[[nodiscard]] bool hits(int armorClass, int attack, const CombatRules& rules, const Random& random,
                        int bonus = 0, int band = 0);

// Whether a spell takes hold of a monster of `level` with `resistance`
// (read from the exe, FUN_00421e90): never from `immune` on (nullopt is
// immune), else when a roll below level + resistance + resistBase falls
// below resistBase.
[[nodiscard]] bool spellHolds(int level, std::optional<int> resistance, const CombatRules& rules,
                              const Random& random);

// What gets through `resistance` of `damage` (read from the exe); nullopt
// is immune.
[[nodiscard]] int resisted(int damage, std::optional<int> resistance, const CombatRules& rules,
                           const Random& random);

// A sharer's part of `experience` shared by `sharers`, with `learning` and
// `hired` percent more of the hirelings (read from the exe).
[[nodiscard]] int experienceShare(int experience, int sharers, SkillLevel learning, const CombatRules& rules,
                                  int hired = 0);

} // namespace mm6r::rules
