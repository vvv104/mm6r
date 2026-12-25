#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/item_bonus_tables.h"
#include "mm6r/data/item_table.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/random.h"
#include "mm6r/rules/shop.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::data {
class SpellTable;
} // namespace mm6r::data

namespace mm6r::rules {

// An artifact that raises the level of the spells of some schools while worn
// in one of `slots` (by EquipmentSlot) and not broken.
struct CastingArtifact {
    std::int32_t item = 0; // in ITEMS.TXT
    std::vector<std::size_t> slots;
    std::vector<std::size_t> schools; // in the order of GuildRules::schools
};

// How a character casts a spell (08): facts of the exe (ADR-0013), the
// `casting` object of a rules file such as rules/mm6.json. Schools are
// those of GuildRules::schools, spells numbered 1 to 99 by them.
struct CastingRules {
    // The level of a school's spells is the level of its skill, then half
    // as much again for a worn item, not broken, of the school's special
    // (by school), then half as much again (of the new level, rounded down)
    // for a worn artifact of `artifacts`; then each hireling adds the levels
    // of its profession (`hirelings`). The mastery is the skill's alone.
    std::vector<std::int32_t> schoolSpecials;
    std::vector<CastingArtifact> artifacts;
    std::map<std::uint32_t, int> hirelings;
    // A school's spells cost nothing in the first minute of the hour
    // ({school, hour}).
    std::vector<std::pair<std::size_t, int>> freeAt;
    // With `failCondition` a cast fails `failPercent` times in a hundred: the
    // spell points are spent and the caster recovers for `failRecovery`.
    int failCondition = -1;
    int failPercent = 0;
    int failRecovery = 0;
    // The recovery after a spell, by its number - 1, at Basic, Expert,
    // Master; less by the level × `recoveryLess` of its number, to 0 at least.
    std::vector<std::array<int, 3>> recovery;
    std::map<int, int> recoveryLess;
    // The spells that shorten their target's recovery left: by the level ×
    // this in ticks, × the rate of the target's worn items (rules::recoveryRate).
    std::map<int, int> recoverySooner;
    // The spells that hurt monsters: those that may be cast instead of a
    // blow (the attack spell, the user's choice after GrayFace's patch).
    std::set<int> damaging;
    // The spells cast at a target: a click on a monster standing, the
    // cast-at-click key held, casts the quick spell at it if it is one of
    // these, else does nothing (read from the exe: Ctrl with the click,
    // 0x420b2d, asks the table of FUN_00421f70).
    std::set<int> clickCasts;
    // The object a spell launches (dobjlist.bin): `objectBase` + the school ×
    // `objectSchool` + (its place in the school - 1) × `objectStep`.
    int objectBase = 0;
    int objectSchool = 0;
    int objectStep = 0;
    // What a spell does to a monster it strikes: `dice` dice and the level ×
    // `levelDice` more, of `sides`, + `bonus` + the level × `levelBonus`;
    // or, with `percent`, `percent` + the level × `levelPercent` percent of
    // the monster's hit points.
    struct Damage {
        int dice = 0;
        int levelDice = 0;
        int sides = 0;
        int bonus = 0;
        int levelBonus = 0;
        int percent = 0;
        int levelPercent = 0;
    };
    std::map<int, Damage> damage;
    // The monster's resistance (MONSTERS.TXT's, by its index) to a spell of
    // each Spells.txt kind (in lower case; the kind's case does not count),
    // `otherResistance` to any other ("Phys", "none"); the spells of
    // `unresisted` are not resisted.
    std::map<std::string, std::size_t, std::less<>> resistances;
    std::size_t otherResistance = 0;
    std::set<int> unresisted;
    // The spells that hurt only the undead (MonsterActRules::undead): Destroy
    // Undead's missile bursts on any monster, harming none else.
    std::set<int> undeadOnly;
    // The spells whose missile must hit as an arrow, with the level ×
    // `hitLevelBonus` added to the roll; the others always strike.
    std::set<int> hitRolled;
    int hitLevelBonus = 0;
    // The spells that launch one missile at the target (or ahead), from
    // `missileHeight` × the party's height up, `highHeight` × for those of
    // `halfHeight`.
    std::set<int> missiles;
    float missileHeight = 0.0f;
    std::set<int> halfHeight;
    float highHeight = 0.0f;
    // The spells that launch a fan of missiles (read from the exe): how
    // many at Normal, Expert and Master (one aims at the target as a
    // missile's), across `fanArc` degrees of the way the party faces, rising
    // as the party looks or (`targetPitch`) to the target.
    struct Fan {
        std::array<int, 3> counts{};
        bool targetPitch = false;
    };
    std::map<int, Fan> fans;
    float fanArc = 0.0f;
    // The spells that strike at once (read from the exe): the monsters
    // within `radius` of the party at Normal, Expert and Master, or (`seen`
    // more than 0) every monster seen no deeper than it; the burst (the
    // spell's object + 1) stands on each.
    struct Area {
        std::array<int, 3> radius{};
        int seen = 0;
    };
    std::map<int, Area> areas;
    // The spells cast only outdoors, or only indoors: the text (GLOBAL.txt)
    // shown elsewhere, nothing spent (read from the exe).
    std::map<int, int> outdoorsOnly;
    std::map<int, int> indoorsOnly;
    // The spells cast only between two hours (from `from` up to, not with,
    // `to`, through midnight when `to` is the smaller), the text shown at
    // other hours, nothing spent (read from the exe: Sun Ray by day, Moon Ray
    // by night).
    struct Hours {
        int from = 0;
        int to = 0;
        int text = 0;
    };
    // Several spans for one spell: any lets it (Divine Intervention's
    // sunrise and sunset).
    std::map<int, std::vector<Hours>> hours;
    // The spells a caster casts only so many times a day by mastery, else
    // `perDayText` (GLOBAL.TXT), nothing spent (read from the exe:
    // Armageddon, Divine Intervention).
    std::map<int, std::array<int, 3>> perDay;
    int perDayText = 0;
    // The spells whose damage is rolled once for every monster struck, no
    // experience given for those slain, healing each character by as much
    // (read from the exe: Moon Ray).
    std::set<int> drains;
    // The spells that act on what the pointer is on as a click does, at any
    // distance: an item picked up, a dead monster searched, a decoration's
    // or a face's event run (read from the exe: Telekinesis).
    std::set<int> farClicks;
    // How far they reach (their description's strength: the level × 1, 2,
    // 3 by mastery; the user's rule, not the exe's anywhere): `hand` (the
    // party's own reach) + `perStrength` × the strength; at mastery
    // `anywhereFrom` or above, anywhere. Without it, anywhere (the exe's).
    struct FarReach {
        float hand = 0.0f;
        float perStrength = 0.0f;
        int anywhereFrom = 0;
    };
    std::optional<FarReach> farReach;
    // The spells that, cast from the book in the turn-based mode, wait for a
    // monster picked by a click in the view; quick and attack spells do not
    // (read from the exe).
    std::set<int> targetPicks;
    // The spells cast on an item picked in a bag of the character window
    // (read from the exe: Golden Touch).
    std::set<int> itemPicks;
    // The spells that turn an item into `percent` by mastery of its value
    // in gold `chance` times in a hundred a level, else break it and show
    // `text` (GLOBAL.TXT); an item numbered `below` or more (ITEMS.TXT) or
    // broken is left as it is, the points spent (read from the exe: Golden
    // Touch).
    struct Gilding {
        std::array<int, 3> percent{};
        int chance = 0;
        int below = 0;
        int text = 0;
    };
    std::map<int, Gilding> gildings;
    // Town Portal (read from the exe): it works `chance` times in a hundred
    // a level of its school, else Spell failed (kSpellFailedText) with
    // nothing spent; at Novice not indoors. Below Master it takes the party
    // to the town of `lastTown` (Party::lastTown: a MapStats row, set as the
    // party enters a house in one of the towns; `defaultTown` for any other),
    // at Master the player picks one of `towns` on its screen (titleText,
    // hintText "Town Portal to %s" with the town's nameText), the points
    // spent on the pick. Each town: its MapStats row, its map, where the
    // party stands (map units) and faces (yaw, 2048 a turn, 0 east).
    struct PortalTown {
        int mapStats = 0;
        std::string map;
        std::array<int, 3> at{};
        int yaw = 0;
        int nameText = 0;
    };
    struct TownPortal {
        int spell = 0;
        int chance = 0;
        int defaultTown = 0;
        int titleText = 0;
        int hintText = 0;
        std::vector<PortalTown> towns; // in the order of the buttons of its screen
    };
    std::optional<TownPortal> townPortal;
    // Lloyd's Beacon (read from the exe): not cast on `refusedMaps` (Spell
    // failed, nothing spent), no roll of a chance; its page opens over the
    // book, the points and the recovery spent on a slot clicked. The slots
    // a character has and the seconds a beacon lasts a level, by mastery
    // (Novice, Expert, Master). The page's texts (GLOBAL.TXT): the titles
    // of its pages, Set and Recall; "Available" on an empty slot of Set;
    // the hints "Recall to %s", "Set %s over %s", "Set to %s"; the time
    // left, one and more hours, one and more days.
    struct LloydsBeacon {
        int spell = 0;
        std::array<int, 3> slots{};
        std::array<std::int64_t, 3> seconds{};
        std::vector<std::string> refusedMaps;
        int setText = 0;
        int recallText = 0;
        int availableText = 0;
        int recallHint = 0;
        int setOverHint = 0;
        int setToHint = 0;
        std::array<int, 2> hourTexts{};
        std::array<int, 2> dayTexts{};
    };
    std::optional<LloydsBeacon> lloydsBeacon;
    // Enchant Item (read from the exe), on an item picked: refused (Spell
    // failed, the item left) for one above item `most`, one with a bonus,
    // a broken one, or a weapon below `weaponMastery`; it works `chance`
    // times in a hundred a level, else breaks the item (Spell failed); an
    // item worth less than `least` (a weapon `leastWeapon`) breaks too, with
    // `cheapText`. Enchanted: a weapon a special bonus; anything else in
    // `specialPercent` of a hundred by mastery (Novice, Expert, Master) a
    // special bonus of `specialLevels` (SPCITEMS.TXT's A ... D), else a
    // standard one of the strength of treasure level `levels` by mastery.
    struct Enchanting {
        int spell = 0;
        int chance = 0;
        std::int32_t most = 0;
        int least = 0;
        int leastWeapon = 0;
        int cheapText = 0;
        int weaponMastery = 0;
        std::array<int, 3> levels{};
        std::array<int, 3> specialPercent{};
        std::string specialLevels;
    };
    std::optional<Enchanting> enchanting;
    // The spells that shake the view for `ticks` (128 a second) by up to
    // `shake` (2048ths of a turn) each way, then strike every monster on the
    // map (read from the exe: Armageddon); not cast while one shakes, with
    // perDayText.
    struct Quake {
        int ticks = 0;
        int shake = 0;
        // The rocks it raises as it begins (game::World::Rocks; found in
        // the exe: 0x429a89); none of object 0.
        struct Rocks {
            std::uint16_t object = 0;
            int count = 0;
            int spread = 0;
            float above = 0.0f;
            int speed = 0;
            int speedRoll = 0;
        } rocks{};
    };
    std::map<int, Quake> quakes;
    // The spells that make the party's food 1 + `perTen` by mastery for
    // each 10 levels (rounded down), if it has less, else `text`
    // (GLOBAL.TXT), the points spent (read from the exe: Create Food).
    struct Food {
        std::array<int, 3> perTen{};
        int text = 0;
    };
    std::map<int, Food> foods;
    // The spells that clear every condition of every character and fill
    // their hit and spell points, ageing the caster `years`, its age bonus
    // no more than `most` (read from the exe: Divine Intervention).
    struct Intervention {
        int years = 0;
        int most = 0;
    };
    std::map<int, Intervention> interventions;
    // The spells cast only from the ground, the text shown in the air,
    // nothing spent (read from the exe: Jump).
    std::map<int, int> groundOnly;
    // The spells whose refusal for the place (in the air, indoors) still
    // costs the caster the cast's recovery, the turn passing on (found in the
    // exe: Jump 0x42492e, Fly 0x4249ac, on to 0x426831 and 0x425ce9); the
    // other refusals of the place cost nothing (0x4297cc).
    std::set<int> refusedRecovers;
    // The spells that throw the party up at so many units a second, the fall
    // hurting no one (read from the exe: Jump, 1000; its description: no
    // falling damage).
    std::map<int, float> jumps;
    // The spells that lay a spell on monsters (read from the exe): its
    // name of rules::MonsterSpells, for `seconds` of game time a level at
    // Normal, Expert and Master and `plus` more, its power by mastery
    // (Shrinking Ray's 2, 3, 4); one missile's on the monster it strikes,
    // or (`mass`) on every monster seen (Turn Undead only on the undead,
    // `undead` 1; Mass Fear not on them, -1); taking hold by
    // rules::spellHolds unless not `resisted`.
    struct Hex {
        std::string spell;
        std::array<int, 3> seconds{};
        int plus = 0;
        std::array<int, 3> power{};
        bool mass = false;
        bool resisted = true;
        int undead = 0;
    };
    std::map<int, Hex> hexes;
    // The spells that darken the world (the user's design: Dark
    // Containment): to black over `in` seconds, black for `hold`, back over
    // `out`; at the black the spell strikes (its `areas`), and on each
    // monster left alive one of `curses` (monster spell slots, or "stun":
    // the stun of the spell `stunAs`, of `stuns`) at random takes
    // hold by its resistance, for 1 to `most` × `ticks` game ticks at random
    // and a power from `power` [least, most] at random, its mastery Normal at
    // the least power and a step up with each above (read from the exe's
    // Dark Containment, which lays them all). It is cast with the WAV file
    // `sound` of audio.snd; with none, the spell's own sound.
    struct Darkness {
        float in = 0.0f;
        float hold = 0.0f;
        float out = 0.0f;
        std::vector<std::string> curses;
        int ticks = 0;
        int most = 0;
        std::array<int, 2> power{};
        std::string sound;
        int stunAs = 0;
    };
    std::map<int, Darkness> darknesses;
    // The spells that take every spell off the monsters seen it takes hold
    // of (read from the exe: Dispel Magic).
    std::set<int> dispels;
    // What an item casts, with no skill and no spell points (read from the
    // exe): at what level and mastery a wand and a scroll do, and the spell
    // of those items (`spells`, by number) whose Mod1 in ITEMS.TXT names
    // another than their name and the exe.
    struct ItemCasts {
        int wandLevel = 0;
        int wandMastery = 1;
        int scrollLevel = 0;
        int scrollMastery = 1;
        std::map<int, int> spells;
    };
    ItemCasts itemCasts;
    // The spells the maps' scripts cast (read from the exe): `swaps` the
    // spell cast in place of another (the arrows' as Cold Beam), those that
    // fly (`flying`) or are laid on every character (`laid`); showers fall
    // outdoors, and what curses (MonsterBlowRules::spellLays) does so within
    // `curseReach` of where it is cast. Any other does nothing.
    struct Scripts {
        std::map<int, int> swaps;
        std::set<int> flying;
        std::set<int> laid;
        float curseReach = 0.0f;
    };
    Scripts scripts;
    // The spells that raise the nearest dead monster seen (read from the
    // exe: Reanimate) whole, if `perLevel` hit points a level by mastery are
    // enough for its kind's (else it stays dead), as hostile as its kind,
    // without treasure; with none seen, `noneText` (GLOBAL.TXT), the points spent.
    struct Reanimate {
        std::array<int, 3> perLevel{};
        int noneText = 0;
    };
    std::map<int, Reanimate> reanimates;
    // How deep the monsters seen are that a spell on them all reaches (read
    // from the exe: the area spells', 4096).
    float massSight = 0.0f;
    // The spells whose missile slays the monster it strikes `percent` of
    // the level a hundred by mastery, then if it takes hold, no experience
    // given (read from the exe: Finger of Death).
    std::map<int, std::array<int, 3>> slays;
    // The spells whose missile stuns the monster it strikes, taking hold:
    // its recovery longer by `perLevel` by mastery × the level + `plus`
    // (read from the exe: Stun), and pushed the way the missile flew at
    // `push` units a second (MonsterActRules::pushKept).
    struct Stun {
        std::array<int, 3> perLevel{};
        int plus = 0;
        float push = 0.0f;
    };
    std::map<int, Stun> stuns;
    // The spells that rain objects (read from the exe: Meteor Shower,
    // Starburst): how many at Normal, Expert and Master onto the target's
    // feet, or `showerAhead` ahead of the party at its height; each starts
    // `showerRise` and a roll under `showerRiseRoll` over it and falls
    // across (each after the first) a roll within `showerSpread` either way.
    std::map<int, std::array<int, 3>> showers;
    float showerAhead = 0.0f;
    float showerRise = 0.0f;
    int showerRiseRoll = 0;
    int showerSpread = 0;
    // The spells lobbed up so many degrees the way the party faces, whatever
    // it looks at (read from the exe: Death Blossom).
    std::map<int, float> lobs;
    // The sparks' group shown over the faces of a spell cast: over the
    // one it is cast on, else over every one (found in the exe: the spell
    // switch's calls of 0x4358f0 from 0x422c93; an overlay not in
    // doverlay.bin is its first one, 0x435c31).
    std::map<int, std::string> sparks;
    // The spells whose object bursts where it falls, striking every monster
    // seen from `burstSight` up it within `burstRadius` of the burst and its
    // own radius (read from the exe); it passes through monsters, but one
    // sent at a target (`missiles`) bursts on the monster it meets (by the
    // descriptions: Fireball, Dragon Breath).
    std::set<int> areaBursts;
    // Such a burst seen from the party's middle and nearer it than its radius
    // and this hurts each character not dead, stoned nor eradicated, its
    // damage rolled for each (read from the exe).
    float burstPartyRadius = 0.0f;
    // The kind of harm (HarmRules::resistedKinds) of a spell's kind in
    // Spells.txt, lower case; any other none (read from the exe).
    std::map<std::string, int, std::less<>> harmKinds;
    float burstRadius = 0.0f;
    float burstSight = 0.0f;
    // A burst's radius of its own by mastery in place of `burstRadius`:
    // Death Blossom larger at Expert, largest at Master (its description;
    // the exe's 512 at all taken for Expert, half less and half more about
    // it, the user's decision).
    std::map<int, std::array<int, 3>> burstRadii;
    // The spells that heal (read from the exe): `bonus` at Normal, Expert
    // and Master, `perLevel` × the level and `dice` rolls of `sides`; one
    // character picked, or (`party`) all. Neither the dead nor the
    // eradicated are healed; no more than the full hit points; above 0 the
    // unconscious come to.
    struct Heal {
        std::array<int, 3> bonus{};
        int perLevel = 0;
        int dice = 0;
        int sides = 0;
        bool party = false;
    };
    std::map<int, Heal> heals;
    std::vector<std::size_t> unhealed; // conditions none is healed in
    std::size_t comesTo = 0;           // the condition gone above 0 hit points
    // The spells that cure `conditions` (by their index in saves) begun less
    // long ago than `window` game seconds × the level at Normal, Expert
    // and Master (the exe's of most, longer than the descriptions, for all:
    // the user's decision); one character picked, or (`party`) all; `weakens`:
    // the one cured is weak from then on (read from the exe).
    struct Cure {
        std::vector<std::size_t> conditions;
        std::array<int, 3> window{};
        bool party = false;
        bool weakens = false;
        // Cured, its hit points come up to at least this and it comes to
        // (seen in the original: the raised live on with few hit points;
        // the exe's code leaves them, to die again); 0 leaves them.
        int raisesTo = 0;
    };
    std::map<int, Cure> cures;
    std::size_t weak = 0;
    // Shared Life (read from the exe): the hit points of those who can act
    // and `perLevel` × the level at Normal, Expert and Master, shared out
    // evenly, no more than each one's full hit points.
    std::map<int, std::array<int, 3>> shared;
    // The spells cast on a character picked (Select Target, GLOBAL.txt
    // `pickText`; read from the exe): the caster recovers at least
    // `pickRecovery` ticks from the pick on.
    std::set<int> picked;
    int pickText = 0;
    int pickRecovery = 0;
    // The spells put on a character or on the party (read from the exe; the
    // lengths are the spells' descriptions, the user's rule): in `slots` of
    // a character's spells (BuffRules::character) or, with `party`, of the
    // party's, of the power `power` + the level × `powerPerLevel`, for
    // `duration` + the level × `durationPerLevel` game seconds, by mastery
    // (Basic, Expert, Master); on a character picked below the mastery
    // `allFrom` (1 Basic, 2 Expert, 3 Master, 4 none), on all from it;
    // `notWeak`: not on one weak.
    struct Enchantment {
        std::vector<std::size_t> slots;
        bool party = false;
        std::array<int, 3> power{};
        std::array<int, 3> powerPerLevel{};
        std::array<int, 3> duration{};
        std::array<int, 3> durationPerLevel{};
        int allFrom = 1;
        bool notWeak = false;
    };
    std::map<int, Enchantment> enchantments;
    // The spells that cast `spells` at once on all at the caster's mastery,
    // with `times` (by mastery, the descriptions' "at N times the skill") in place
    // of a power a level that grows with the mastery (one that does not
    // stays: the exe's powers), each lasting as at the level × `times` (the
    // user's decision; the exe's Day of Protection lasts otherwise).
    struct Together {
        std::vector<int> spells;
        std::array<int, 3> times{};
    };
    std::map<int, Together> together;
    // The sound of a spell cast: `soundBase` + the school × `soundSchool` +
    // (its place in the school - 1) × `soundStep`.
    int soundBase = 0;
    int soundSchool = 0;
    int soundStep = 0;
};

[[nodiscard]] core::Result<CastingRules> parseCasting(std::string_view json, std::string_view source,
                                                      const CharacterRules& characters);
[[nodiscard]] core::Result<CastingRules> loadCasting(const std::filesystem::path& file,
                                                     const CharacterRules& characters);

// The level and mastery a spell is cast at.
struct SpellPower {
    int level = 0;
    Mastery mastery = Mastery::None;
};

// What using `item` casts: a scroll (equip stat Sscroll) or a wand
// (WeaponW), the spell of its Mod1 "S<n>" or of ItemCasts::spells; nullopt
// for another item.
struct ItemCast {
    int spell = 0;
    SpellPower power;
    bool scroll = false;
};
[[nodiscard]] std::optional<ItemCast> itemCast(const CastingRules& rules, const data::Item& item);

// The wand in `character`'s main hand that is whole and has a charge.
[[nodiscard]] std::optional<ItemCast> wandCast(const CastingRules& rules, const data::ItemTable& items,
                                               const Character& character);
// A charge of the wand in the main hand spent; with none left it is gone
// (read from the exe).
void spendCharge(const data::ItemTable& items, Character& character);

// Every spell of a school, by number (--learn=all).
[[nodiscard]] std::vector<int> allSpells(const GuildRules& guilds);

// For checks (--learn): `character` knows `spells`, its skill in each one's
// school at least 10 at Master, and has at least 100 spell points; whatever
// its class allows. Spells of no school are passed over; with none, nothing
// changes.
void teachForChecks(const CharacterRules& characters, const GuildRules& guilds, Character& character,
                    std::span<const int> spells);

// The power `character` casts `spell` at, with the hirelings of
// `professions`; mastery None if it has no skill in the spell's school.
// How far a spell of `farClicks` cast at `power` reaches (CastingRules::farReach).
[[nodiscard]] float farClickReach(const CastingRules& rules, SpellPower power) noexcept;

[[nodiscard]] SpellPower spellPower(const CastingRules& rules, const CharacterRules& characters,
                                    const GuildRules& guilds, const Character& character, int spell,
                                    std::span<const std::uint32_t> professions);

// The spell points `spell` costs at `mastery` (Spells.txt), nothing at a
// free hour of its school (`hour`, `minute` of the day); 0 for no spell.
[[nodiscard]] int spellCost(const CastingRules& rules, const GuildRules& guilds,
                            const data::SpellTable& spells, int spell, Mastery mastery, int hour, int minute);

// The recovery after `spell` cast at `power`, in the exe's units (× the
// combat's recoveryScale to ticks).
[[nodiscard]] int spellRecovery(const CastingRules& rules, int spell, SpellPower power) noexcept;

// `target`'s recovery left after `spell` cast on it at `power`: shorter by the
// level × its `recoverySooner` in ticks, × `ratePercent` / 100 (the rate of
// the target's worn items), to 0 at least; other spells leave it.
void hastenRecovery(const CastingRules& rules, int spell, SpellPower power, Character& target,
                    int ratePercent) noexcept;

// What starting a cast that costs `cost` does: with too few spell points
// nothing; failed (a roll of `random` under `failCondition`) the points are
// spent and the character recovers `failRecovery` × `recoveryScale` ticks;
// else Ready and nothing done yet.
enum class CastStart : std::uint8_t { Ready, NoPoints, Failed };
[[nodiscard]] CastStart startCast(const CastingRules& rules, Character& character, int cost,
                                  float recoveryScale, const Random& random);

// Whether `spell` may be the attack spell.
[[nodiscard]] bool damaging(const CastingRules& rules, int spell) noexcept;
// Whether a click with the cast-at-click key held casts `spell`, the quick spell.
[[nodiscard]] bool castAtClick(const CastingRules& rules, int spell) noexcept;

// The object `spell` launches and the sound of its casting; 0 for no spell
// of a school.
[[nodiscard]] std::uint16_t spellObject(const CastingRules& rules, const GuildRules& guilds,
                                        int spell) noexcept;
[[nodiscard]] std::uint32_t spellSound(const CastingRules& rules, const GuildRules& guilds,
                                       int spell) noexcept;

// Whether `spell` at `mastery` is cast on a character picked.
[[nodiscard]] bool castOnPick(const CastingRules& rules, int spell, Mastery mastery) noexcept;

// Puts `spell` (CastingRules::Enchantment, Together), cast by the character
// at `caster` at `power`, on `target` of `party`, on all of them, or on the
// party's spells `partyBuffs`, from `now` (game ticks, `ticksPerMinute` of
// them a minute), as putBuff. False if `spell` is none such.
bool enchant(const CastingRules& rules, int spell, SpellPower power, std::size_t caster,
             std::span<Character> party, std::optional<std::size_t> target, Buffs& partyBuffs,
             std::int64_t now, std::int64_t ticksPerMinute);

// Puts the lasting `spell` (CastingRules::Enchantment) as `buff` says on the
// party's spells or on every character of `party`; false if it is none.
bool enchantAll(const CastingRules& rules, int spell, const Buff& buff, std::span<Character> party,
                Buffs& partyBuffs);

// What a heal or a cure, `spell` at `power`, does to `target` of
// `fullHitPoints` at `now` (game ticks, `ticksPerMinute` of them a minute),
// rolling by `random` (CastingRules::Heal, Cure). Whether it changed.
bool mend(const CastingRules& rules, int spell, SpellPower power, Character& target, int fullHitPoints,
          std::int64_t now, std::int64_t ticksPerMinute, const Random& random);

// Shared Life at `power` among `party` (CastingRules::shared): `full` their
// full hit points, `able` whether each can act.
void shareLife(const CastingRules& rules, int spell, SpellPower power, std::span<Character> party,
               std::span<const int> full, std::span<const std::uint8_t> able);

// How many objects `spell` rains at `mastery`; 0 for one that does not.
[[nodiscard]] int showerCount(const CastingRules& rules, int spell, Mastery mastery) noexcept;

// How far around the party `spell` strikes at `mastery` (CastingRules::Area);
// 0 for one that does not, or that strikes the monsters seen.
[[nodiscard]] int areaRadius(const CastingRules& rules, int spell, Mastery mastery) noexcept;

// Whether `spell` may be cast at `hour` (0..23) by `hours`; any spell
// without hours may.
[[nodiscard]] bool castAtHour(const CastingRules& rules, int spell, int hour) noexcept;

// How many missiles `spell` launches in its fan at `mastery`; 0 for one
// that is not a fan.
[[nodiscard]] int fanCount(const CastingRules& rules, int spell, Mastery mastery) noexcept;

// The radius a burst of `spell` cast at `mastery` strikes within; 0 for
// one that does not burst.
[[nodiscard]] float burstRadius(const CastingRules& rules, int spell, Mastery mastery) noexcept;

// The height a missile of `spell` leaves at, a part of the party's.
[[nodiscard]] float missileHeight(const CastingRules& rules, int spell) noexcept;

// What `spell` cast at `level` does to a monster of `hitPoints` (rolled
// with `random`), before its resistance; 0 for a spell without damage.
// Heals `target` of `fullHitPoints` by `amount` unless it is past
// healing (CastingRules::unhealed), bringing it to its senses above 0.
// Whether it did.
bool healBy(const CastingRules& rules, Character& target, int amount, int fullHitPoints);

// What Golden Touch, `spell` at `power`, did to `item` of `value`
// The town Town Portal takes the party to below Master: that of
// `lastTown` (a MapStats row), else the default one; null if the rules
// have neither.
[[nodiscard]] const CastingRules::PortalTown* portalTown(const CastingRules::TownPortal& portal,
                                                         int lastTown) noexcept;

// Whether Town Portal may be cast at `mastery` where the party is (read
// from the exe: at Novice not indoors).
[[nodiscard]] bool portalAllowed(Mastery mastery, bool indoor) noexcept;

// Lloyd's Beacon: the slots a character has at `mastery` (0 at none, at
// most Character::kBeacons); how many game ticks (`ticksPerMinute` a
// minute) a beacon set at `mastery` and `level` lasts; whether it may be
// cast on the map `file` (any letter case).
[[nodiscard]] std::size_t beaconSlots(const CastingRules::LloydsBeacon& beacon, Mastery mastery) noexcept;
[[nodiscard]] std::int64_t beaconTicks(const CastingRules::LloydsBeacon& beacon, Mastery mastery, int level,
                                       std::int64_t ticksPerMinute) noexcept;
[[nodiscard]] bool beaconAllowed(const CastingRules::LloydsBeacon& beacon, std::string_view file) noexcept;
// The time a beacon has left, `ticks`, as its slot says it (read from the
// exe): the hours begun up to 23, else the days begun.
struct BeaconTimeLeft {
    std::int64_t count = 0;
    bool days = false;
};
[[nodiscard]] BeaconTimeLeft beaconTimeLeft(std::int64_t ticks, std::int64_t ticksPerMinute) noexcept;

// What Enchant Item at `power` did to `item` (of the kind `kind`, worth
// `value`), as CastingRules::Enchanting says: refused it, enchanted it,
// broke it (Spell failed), or broke it as too cheap (cheapText); the
// bonuses picked as the exe picks them from `standard` and `special`.
struct Enchanted {
    enum class Kind : std::uint8_t { Refused, Enchanted, Broken, TooCheap };
    Kind kind = Kind::Refused;
};
[[nodiscard]] Enchanted enchant(const CastingRules::Enchanting& rules, SpellPower power, CharacterItem& item,
                                const data::Item& kind, int value, const data::StandardBonusTable& standard,
                                const data::SpecialBonusTable& special, const Random& random);

// (CastingRules::gildings): left it, turned it into `gold` (the caller
// takes it away), or broke it.
struct Gilded {
    enum class Kind : std::uint8_t { Left, Gold, Broken };
    Kind kind = Kind::Left;
    int gold = 0;
};
[[nodiscard]] Gilded gild(const CastingRules& rules, int spell, SpellPower power, CharacterItem& item,
                          int value, const Random& random);

// The food `spell` at `power` makes (CastingRules::foods), 0 none.
[[nodiscard]] int foodMade(const CastingRules& rules, int spell, SpellPower power) noexcept;

// Divine Intervention, `spell` (CastingRules::interventions), by `caster`
// on `party` of `fullHitPoints` and `fullSpellPoints`.
void intervene(const CastingRules& rules, int spell, std::size_t caster, std::span<Character> party,
               std::span<const int> fullHitPoints, std::span<const int> fullSpellPoints);

// Whether `caster` may cast `spell` at `mastery` today (CastingRules::perDay).
[[nodiscard]] bool castsLeftToday(const CastingRules& rules, const Character& caster, int spell,
                                  Mastery mastery);

[[nodiscard]] int spellDamage(const CastingRules& rules, int spell, int level, int hitPoints,
                              const Random& random);

// The kind of harm a character takes from a spell of `kind` (Spells.txt;
// CastingRules::harmKinds), 0 none.
[[nodiscard]] int spellHarmKind(const CastingRules& rules, std::string_view kind);

// The monster's resistance (by its index in MONSTERS.TXT) to `spell` of
// the Spells.txt kind `kind`; nullopt: not resisted (`unresisted`).
[[nodiscard]] std::optional<std::size_t> spellResistance(const CastingRules& rules, int spell,
                                                         std::string_view kind);

} // namespace mm6r::rules
