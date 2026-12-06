#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/random.h"
#include "mm6r/rules/shop.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <set>
#include <span>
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
    // The spells that hurt monsters: those that may be cast instead of a
    // blow (the attack spell, the user's choice after GrayFace's patch).
    std::set<int> damaging;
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

// The power `character` casts `spell` at, with the hirelings of
// `professions`; mastery None if it has no skill in the spell's school.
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

// What starting a cast that costs `cost` does: with too few spell points
// nothing; failed (a roll of `random` under `failCondition`) the points are
// spent and the character recovers `failRecovery` × `recoveryScale` ticks;
// else Ready and nothing done yet.
enum class CastStart : std::uint8_t { Ready, NoPoints, Failed };
[[nodiscard]] CastStart startCast(const CastingRules& rules, Character& character, int cost,
                                  float recoveryScale, const Random& random);

// Whether `spell` may be the attack spell.
[[nodiscard]] bool damaging(const CastingRules& rules, int spell) noexcept;

} // namespace mm6r::rules
