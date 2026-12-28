#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// How monsters act and move (08): facts of the exe (ADR-0013), the
// `monsterActs` object of a rules file such as rules/mm6.json. Times are in
// ticks, 128 to a second; distances in map units.
//
// Each step the exe moves at most `nearMost` monsters as near the party:
// the nearest whose distance less their radius is below `nearOutdoors`
// (outdoors) or `nearIndoors` (indoors, those seen from the party, no
// farther than `sightIndoors` from it, or seen before, and those in the
// party's sector). The dead, the dying and the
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
// A monster's hostility (MONSTERS.TXT Hst) of n (1 to 3) becomes `hostile`
// when the party comes nearer than `anger`[n]. A hostile monster nearer
// than `attackReach` fights: hand to hand it walks straight at the party
// for at most `chaseNear` ticks within `closeReach`, else zigzags at it
// turned by `chaseTurn` either way for at most `chaseFar` ticks (its
// second attack: `chaseLong` and a roll below it); within `meleeReach` it
// strikes and cannot again for its recovery (MONSTERS.TXT Rec) times
// `recoveryScale` ticks, standing facing the party meanwhile (that long
// again, or `stand` and a roll below `faceSpread`). One that shoots or
// casts circles the party meanwhile, aiming `circleTurn` aside of it, for
// `circleTicks`. One that cannot see the party circles it `blindTicks`.
//
// A hostile monster going at the party that walks into others nearer the
// party shoves them on before it, going `shove` of its pace meanwhile (the
// user's design: the exe lets them stand in each other, which ours do not;
// 0, or without it, they stop it).
//
// A walking monster goes at its speed (MONSTERS.TXT), at most `fastest`
// units a second. A walking monster's animation runs on the map's time,
// `walkOffset` ticks further for each next monster; the others' from the
// start of their action.
// What monsters shoot and cast (read from the exe): the dobjlist.bin object
// a word of MONSTERS.TXT's first attack's missile makes (`first`, upper
// case) and of its second's (`second`: the exe reads the two from different
// lists); for monsters of `kinds` the object `from` is `to` instead. A spell
// (MONSTERS.TXT's first word of it, upper case) is a number by
// `spellWords`, and those that fly the object of `spellObjects`. A missile
// leaves its monster at `attackHeight` of its height, a spell at
// `spellHeight`. Struck, an object becomes the next one (its id + 1) if
// there is one, or that of `bursts`; else it is gone. One of `shatters`
// struck strikes nothing and is gone into `pieces` of `into` at `speed`,
// level, the first `turn` (radians) round from the way it flew, each the
// next `turn` on (read from the exe: Ice Blast). A missile, the
// monsters' or the party's, farther than `reach` from the party is gone
// (the user's choice: the exe does so in its turn-based mode alone). One
// that meets anything (a trap's, cast by a map's script, never: the
// original as the user saw it), a wall, a floor, a ceiling or a target, `lostBeyond`
// or farther from where it set out is gone, striking nothing, unless its
// object is of `neverLost` (read from the exe); 0 for no such bound.
struct MissileRules {
    struct Swap {
        std::vector<int> kinds;
        std::uint16_t from = 0;
        std::uint16_t to = 0;
    };
    std::map<std::string, std::uint16_t, std::less<>> first;
    std::map<std::string, std::uint16_t, std::less<>> second;
    std::vector<Swap> swaps;
    std::map<std::string, int, std::less<>> spellWords;
    std::map<int, std::uint16_t> spellObjects;
    float attackHeight = 0.0f;
    float spellHeight = 0.0f;
    std::map<std::uint16_t, std::uint16_t> bursts;
    struct Shatter {
        std::uint16_t into = 0;
        int pieces = 0;
        float turn = 0.0f;
        float speed = 0.0f;
    };
    std::map<std::uint16_t, Shatter> shatters;
    float reach = 0.0f;
    float lostBeyond = 0.0f;
    std::vector<std::uint16_t> neverLost;
    // A missile of `pictureReach` meets the party and the monsters as far
    // out as its picture reaches, not its object's radius (the user's design,
    // deviations S25: the fireball's radius of 16 let its picture, some 55
    // across from its middle, fill the view before it burst); walls still by
    // its radius.
    std::vector<std::uint16_t> pictureReach;
    // The party's missiles of `deflected` meeting a monster glance off it:
    // their speed along the ground turned straight away from its middle,
    // the whole slowed to `deflectKeep` of it, the monster flinching unhurt
    // (found in the exe: 0x45c984 for Meteor Shower's and Starburst's,
    // 0x463629, 0x46375d).
    std::vector<std::uint16_t> deflected;
    float deflectKeep = 1.0f;
};

struct MonsterActRules {
    std::int32_t stand = 0;
    int fidgetPercent = 0;
    std::int32_t walkOffset = 0;
    std::size_t nearMost = 0;
    float nearOutdoors = 0.0f;
    float nearIndoors = 0.0f;
    float sightIndoors = 0.0f;
    std::array<float, 5> wanderRadius{};
    int pausePercent = 0;
    std::int32_t pause = 0;
    std::int32_t pauseSpread = 1;
    int turnSpread = 1;
    std::int32_t walkTicks = 0;
    std::int32_t bump = 0;
    float fastest = 0.0f;
    // A monster in the air that does not fly (or no longer can: dying or
    // dead) falls at this, units a second each second (the exe's 40 each
    // tick, eight times what an object falls at).
    float fallGravity = 0.0f;
    // A monster pushed (Stun) goes the way of the push, which keeps `pushKept`
    // of its speed each frame of the exe, `pushFramesPerSecond` of them a
    // second, until it is slower than `pushStops` units a second.
    float pushKept = 0.0f;
    float pushFramesPerSecond = 0.0f;
    float pushStops = 0.0f;
    std::vector<int> waterKinds{};
    int shoreTurn = 0;
    std::int32_t shoreFlee = 0;
    std::uint8_t hostile = 0;
    std::array<float, 4> anger{};
    float meleeReach = 0.0f;
    float closeReach = 0.0f;
    float attackReach = 0.0f;
    std::int32_t chaseNear = 0;
    std::int32_t chaseFar = 0;
    std::int32_t chaseLong = 1;
    int chaseTurn = 0;
    int circleTurn = 0;
    std::int32_t circleTicks = 0;
    std::int32_t blindTicks = 0;
    float recoveryScale = 0.0f;
    // The spells a monster may have on it, each in its slot of the nine the
    // exe keeps (read from the exe): what each does is the engine's; the
    // undead are the kinds of dmonlist.bin listed.
    std::map<std::string, std::size_t, std::less<>> spellSlots{};
    std::vector<int> undead{};
    // Who runs from the party within `fleeReach` (read from the exe): one in
    // fear, and a hostile one left less than `fleeWounded` of its hit points
    // by its kind of mind (MONSTERS.TXT AI Type, lower case; one not named
    // never). It turns `fleeTurn` (of 2048 to a turn) and a roll below
    // `fleeTurnSpread` from the way to the party, and runs as long as the
    // way to the party would take it, at most `fleeMost` ticks. A yell makes
    // those not hostile within `yellReach` run so too.
    std::map<std::string, float, std::less<>> fleeWounded{};
    float fleeReach = 0.0f;
    float yellReach = 0.0f;
    std::int32_t fleeMost = 0;
    int fleeTurn = 0;
    int fleeTurnSpread = 1;
    std::int32_t faceSpread = 1;
    float shove = 0.0f;
    MissileRules missiles{}; // the `missiles` object; none without it
    // The ways monsters look for (the user's design: the exe's look for
    // none; none without it). A hostile one within `attackReach` that does
    // not see the party goes round to it; farther it has lost it and walks
    // back to its place, till within `home`. Over cells of `cellIndoors` or
    // `cellOutdoors`, at most `most` places to a way and `atOnce` a step of
    // the game, for one monster after another; one that found none or stuck
    // looks again after `again` ticks. Not down a drop of more than `drop`.
    struct Ways {
        float cellIndoors = 0.0f;
        float cellOutdoors = 0.0f;
        std::size_t most = 0;
        std::size_t atOnce = 0;
        std::int32_t again = 0;
        float home = 0.0f;
        float drop = 0.0f;
    };
    std::optional<Ways> ways{};
    // Who sees a monster hurt or slain by the party (read from the exe):
    // each other one that can act (not stone, held, dying, dead or gone),
    // not hostile, of its family (MONSTERS.TXT number less 1, over
    // `family`) and nearer than `reach` to it by the exe's approximate
    // length, no line of sight, turns hostile. The families of `oneFamily`
    // are one, for one of them hurt or slain. A blow costs the reputation
    // `hurt` for one not hostile yet, a kill `slain` for one whose kind is at
    // peace, but in the Arena's fight. None without the object.
    struct Witnesses {
        float reach = 0.0f;
        int family = 1;
        std::vector<int> oneFamily;
        int hurt = 0;
        int slain = 0;
    };
    std::optional<Witnesses> witnesses{};
};

// The `monsterActs` object of `json`; the defaults when there is none.
[[nodiscard]] core::Result<MonsterActRules> parseMonsterActs(std::string_view json, std::string_view source);

} // namespace mm6r::rules
