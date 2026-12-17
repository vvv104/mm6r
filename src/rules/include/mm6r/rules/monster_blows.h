#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/item_table.h"
#include "mm6r/data/monster_table.h"
#include "mm6r/rules/casting.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/harm.h"
#include "mm6r/rules/random.h"

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// How a monster's blow, shot or spell hurts the party (08): facts of the
// exe (ADR-0013), the `monsterBlows` object of a rules file such as
// rules/mm6.json.
struct MonsterBlowRules {
    // A blow or a roll-checked shot hits a character of armor class AC when
    // 1 + random(AC + `hitLevelTimes` × the monster's level + `hitBase`) is
    // above AC + `hitAbove`.
    int hitBase = 0;
    int hitLevelTimes = 0;
    int hitAbove = 0;
    // A cursed monster misses `cursedMissPercent` times in a hundred.
    int cursedMissPercent = 0;
    // The kind of hurt (HarmRules) of an attack's word in MONSTERS.TXT: the
    // longest lower-case beginning of the word found here.
    std::map<std::string, int, std::less<>> kinds;
    // The objects whose hit is rolled against the armor class (an arrow, a
    // laser); any other missile always hits.
    std::vector<std::uint16_t> rolledObjects;
    // A blow sounds as one of `metalSounds` on body armor of a skill of
    // `metalArmor` not broken, else as one of `fleshSounds`.
    std::vector<std::string> metalArmor;
    std::vector<std::uint32_t> metalSounds;
    std::vector<std::uint32_t> fleshSounds;
    // In real time the character struck cannot act for at least
    // (`recoveryBase` - the effect of its Endurance) × `recoveryScale` ticks.
    int recoveryBase = 0;
    float recoveryScale = 0.0f;
    // Hit points left from 1 to `lowHitPoints` after a blow: the character's
    // reaction to it.
    int lowHitPoints = 0;
    // A blow falls when the party is within `reach` of the monster's middle
    // and seen from it, at the end of its attack.
    float reach = 0.0f;
    // A monster's missile of these objects bursting within `areaReach` of
    // the party hurts every character (one not dead, stoned or eradicated)
    // with a roll of its own.
    std::vector<std::uint16_t> areaObjects;
    float areaReach = 0.0f;
    // Whom a monster strikes first (its preference in MONSTERS.TXT): of
    // these in turn, the first whose letter it has and of whom one able is
    // in the party; a letter for a class line (`line`, any of its tiers) or
    // a sex (`sex`), -1 for none (the exe's order; the user's decision: the
    // exe compares the class byte alone, so a promoted one never matches and
    // a sex matches a class).
    struct Preference {
        char letter = 0;
        int line = -1;
        int sex = -1;
    };
    std::vector<Preference> preferences;
    // An arrow or a laser (`rolledObjects`) is halved for each of: the
    // character's buff `halvingBuff` on, an item of a special of
    // `halvingSpecials` worn, body armor of `halvingArmor`, an item of
    // `halvingHands` in a hand (none broken).
    std::string halvingBuff;
    std::vector<std::int32_t> halvingSpecials;
    std::vector<std::int32_t> halvingArmor;
    std::vector<std::int32_t> halvingHands;

    // What a monster's hit also does (its bonus in MONSTERS.TXT): the first
    // whose `word` is in the lower-case cell, tried after the hurt with a
    // chance in a hundred of the number after it × the monster's level. It
    // lands when random(R + the effect of Luck + `specialRoll`) is below
    // `specialRoll`; R is `resist`: a statistic's effect, a resistance
    // (fire, cold, electricity, poison, magic), or "item": `itemTimes` × (the
    // item's bonus + its `materials` number).
    struct Special {
        std::string word;
        std::string resist;
        // What it does: the condition `condition` begins (`zeroHitPoints`,
        // `zeroSpellPoints` above 0 come to 0); an item `breaks` ("any" in
        // the bag or worn, "armor": the body armor or a shield held,
        // "weapon": the bow or a weapon held); one of the bag `steals`; the
        // character `ages` years; its spell points are `drained`.
        int condition = -1;
        bool zeroHitPoints = false;
        bool zeroSpellPoints = false;
        std::string breaks;
        bool steals = false;
        int ages = 0;
        bool drained = false;
        // An item worn, not broken, of a special of `specials` or of a number
        // of `items` keeps it off.
        std::vector<std::int32_t> specials;
        std::vector<std::int32_t> items;
        int reaction = -1;
        std::uint32_t sound = 0;
        // The sparks' group shown over the face of the one it lands on
        // (found in the exe: 0x48197e), and of the one an item worn kept it
        // off (stone's: 0x48161d to the overlay 0, the first one, 0x435c31);
        // empty for none.
        std::string spark;
        std::string keptSpark;
    };
    std::vector<Special> specials;
    int specialRoll = 0;
    // Only items numbered below `specialItemsBelow` break or are stolen.
    std::int32_t specialItemsBelow = 0;
    int itemTimes = 0;
    std::map<std::string, int, std::less<>> materials;
    std::vector<std::string> shieldStats;
    std::vector<std::string> weaponStats;
    // The spells monsters cast that fly nothing (08): those that try a
    // special (its `word`) on each character able to act (Mass Curse); the
    // special of one a missile slays (CastingRules::slays, Finger of
    // Death); what keeps a character's spells from being dispelled
    // (Special::resist) and the spark over the face of one that lost them.
    std::map<int, std::string> spellLays;
    std::string spellSlays;
    std::string dispelResist;
    std::string dispelSpark;
};

[[nodiscard]] core::Result<MonsterBlowRules> parseMonsterBlowRules(std::string_view json,
                                                                   std::string_view source);

// Which of a monster's attacks lands (MONSTERS.TXT): its first, its second
// or its spell.
enum class MonsterAttack : std::uint8_t { First, Second, Spell };

// Whether a monster of `level` hits a character of `armorClass`.
[[nodiscard]] bool monsterHits(const MonsterBlowRules& rules, int armorClass, int level,
                               const Random& random);

// The damage of `attack` of a monster of `kind` on a character of
// `hitPoints`; for its spell, the spell's number `spell`. Each attack adds
// its own bonus (the user's decision: the exe's second adds the first's). A
// spell hurts as
// the party's (rules::spellDamage) at the monster's skill as the level, no
// attack's bonus (the user's decision: the exe's (1 or skill)d2 + the first
// attack's bonus is no spell's).
[[nodiscard]] int monsterDamage(const CastingRules& casting, const data::MonsterKind& kind,
                                MonsterAttack attack, int spell, int hitPoints, const Random& random);

// The kind of hurt of `attack` of a monster of `kind`; -1 for a word not
// known; its spell's by `spellKind`, the spell's kind in Spells.txt
// (rules::spellHarmKind; the user's decision: the exe's is always Fire).
[[nodiscard]] int monsterDamageKind(const MonsterBlowRules& rules, const CastingRules& casting,
                                    const data::MonsterKind& kind, MonsterAttack attack,
                                    std::string_view spellKind);

// Who a monster's blow reaches (read from the exe): with `everyone` (a
// burst) each character not dead, stoned or eradicated; else one picked at
// random of those none of HarmRules::out keeps from acting but sleep, or
// the first when there is none.
[[nodiscard]] std::vector<std::size_t> monsterTargets(const HarmRules& harm, const MonsterBlowRules& rules,
                                                      std::string_view preference,
                                                      std::span<const Character> characters, bool everyone,
                                                      const Random& random);

// The sound of a blow hand to hand on a character wearing `armor` (its kind
// in ITEMS.TXT, not broken; null for none).
[[nodiscard]] std::uint32_t blowSound(const MonsterBlowRules& rules, const data::Item* armor,
                                      const Random& random);

// The ticks a blow in real time puts off a character with `endurance` (the
// effect of its Endurance) from acting.
[[nodiscard]] int blowRecovery(const MonsterBlowRules& rules, int endurance);

// The halvings of a hit of a monster's arrow or laser on `character`.
[[nodiscard]] int missileHalvings(const MonsterBlowRules& rules, const CharacterRules& characterRules,
                                  const Character& character);

// What the hits of a monster of `kind` also do; null for nothing.
[[nodiscard]] const MonsterBlowRules::Special* monsterSpecial(const MonsterBlowRules& rules,
                                                              const data::MonsterKind& kind);

// What a character resists a special with: the effects of its statistics
// (CharacterRules::effectOf), its resistances, the effect of its Luck.
struct SpecialResists {
    std::array<int, kStatistics> statistics{};
    std::array<int, 5> resistances{};
    int luck = 0;
};

// Whether what `resist` (Special::resist, but "item") keeps off lands: when
// random(R + the effect of Luck + `specialRoll`) is below `specialRoll`
// (read from the exe).
[[nodiscard]] bool specialLands(const MonsterBlowRules& rules, std::string_view resist,
                                const SpecialResists& resists, const Random& random);

// The special of the word `word` (lower case); null for none.
[[nodiscard]] const MonsterBlowRules::Special* specialNamed(const MonsterBlowRules& rules,
                                                            std::string_view word);

// What came of a special: whether it landed (an item kept it off: landed
// with nothing done), the reaction, the sound and the sparks' group (-1, 0,
// empty for none).
struct SpecialStrike {
    bool landed = false;
    int reaction = -1;
    std::uint32_t sound = 0;
    std::string spark;
};

// `special` tried on `character` at the clock's `now` (read from the exe).
SpecialStrike strikeSpecial(const MonsterBlowRules& rules, const MonsterBlowRules::Special& special,
                            const data::ItemTable& items, const SpecialResists& resists, Character& character,
                            std::int64_t now, const Random& random);

} // namespace mm6r::rules
