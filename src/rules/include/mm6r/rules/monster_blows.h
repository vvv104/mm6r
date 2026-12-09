#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/item_table.h"
#include "mm6r/data/monster_table.h"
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
    // A spell's damage: `spellSides`-sided dice, one for the spells of
    // `oneDieSpells`, as many as its skill for the rest, plus the first
    // attack's bonus; of kind `spellKind`.
    int spellSides = 0;
    std::vector<int> oneDieSpells;
    int spellKind = 0;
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
};

[[nodiscard]] core::Result<MonsterBlowRules> parseMonsterBlowRules(std::string_view json,
                                                                   std::string_view source);

// Which of a monster's attacks lands (MONSTERS.TXT): its first, its second
// or its spell.
enum class MonsterAttack : std::uint8_t { First, Second, Spell };

// Whether a monster of `level` hits a character of `armorClass`.
[[nodiscard]] bool monsterHits(const MonsterBlowRules& rules, int armorClass, int level,
                               const Random& random);

// The damage of `attack` of a monster of `kind`; for its spell, the spell's
// number `spell` (read from the exe: the second attack adds the first's
// bonus, never its own).
[[nodiscard]] int monsterDamage(const MonsterBlowRules& rules, const data::MonsterKind& kind,
                                MonsterAttack attack, int spell, const Random& random);

// The kind of hurt of `attack` of a monster of `kind`; -1 for a word not
// known.
[[nodiscard]] int monsterDamageKind(const MonsterBlowRules& rules, const data::MonsterKind& kind,
                                    MonsterAttack attack);

// Who a monster's blow reaches (read from the exe): with `everyone` (a
// burst) each character not dead, stoned or eradicated; else one picked at
// random of those none of HarmRules::out keeps from acting but sleep, or
// the first when there is none.
[[nodiscard]] std::vector<std::size_t> monsterTargets(const HarmRules& harm,
                                                      std::span<const Character> characters, bool everyone,
                                                      const Random& random);

// The sound of a blow hand to hand on a character wearing `armor` (its kind
// in ITEMS.TXT, not broken; null for none).
[[nodiscard]] std::uint32_t blowSound(const MonsterBlowRules& rules, const data::Item* armor,
                                      const Random& random);

// The ticks a blow in real time puts off a character with `endurance` (the
// effect of its Endurance) from acting.
[[nodiscard]] int blowRecovery(const MonsterBlowRules& rules, int endurance);

} // namespace mm6r::rules
