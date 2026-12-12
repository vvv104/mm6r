#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/random.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

// Herbs and potions eaten, drunk and mixed (read from the exe, FUN_00459040
// and the function at 0x00410a40): the `potions` object of a rules file.
// What mixing makes is the player's USEITEMS.TXT (data::PotionTable).
struct PotionRules {
    // What one does to who takes it; what is 0, empty or false it leaves.
    struct Effect {
        int hitPoints = 0; // healed up to all of them, waking the unconscious; none of the dead
        int spellPoints = 0;
        // The bonuses until the next rest, set, not added.
        int statistics = 0;
        int armorClass = 0;
        int resistances = 0;
        int level = 0;
        std::vector<std::size_t> cures;
        std::optional<std::size_t> condition; // it begins
        std::optional<std::size_t> buff;      // the slot of a spell, `buffPower`
        // For one with no more than all its points: so many more, past them;
        // `age` years older if it took.
        int pastHitPoints = 0;
        int pastSpellPoints = 0;
        int age = 0;
        // An essence, once for each: this statistic raised for good.
        std::optional<std::size_t> essence;
        std::optional<Statistic> raises;
        int raisesBy = 0;
        std::vector<Statistic> lowers; // for good, down to `leastStatistic`
        int lowersBy = 0;
        bool rejuvenates = false; // magical ageing undone
    };
    std::map<int, Effect> effects; // by the number in ITEMS.TXT
    int buffPower = 0;
    Mastery buffMastery = Mastery::None;
    std::int64_t buffMinutes = 0;
    int leastStatistic = 0;
    std::set<std::size_t> unhealed; // the conditions whose bearers are not healed
    std::size_t unconscious = 0;
    int recovery = 0; // CombatRules::recovery's units, after it
    // The empty bottle and the other numbers that stand for it, what mixes
    // (first to last), and the auto note of a potion: its number less this.
    int bottle = 0;
    std::pair<int, int> otherBottles;
    std::pair<int, int> mixed;
    int noteBelow = 0;
    // A mix gone wrong: hurt by `least` to `most` of `harmKind`, `breaks`
    // items picked at random of those numbered up to `breakable` (-1: all of
    // them), or `eradicated`. It bursts as `burst` before the party.
    struct Mishap {
        int least = 0;
        int most = 0;
        int breaks = 0;
        bool eradicates = false;
    };
    std::array<Mishap, 4> mishaps{};
    std::size_t eradicated = 0;
    int harmKind = 0;
    int breakable = 0;
    std::uint16_t burst = 0;
    float burstAhead = 0.0f;
};

[[nodiscard]] core::Result<PotionRules> parsePotions(std::string_view json, std::string_view source,
                                                     const CharacterRules& characters);

// `character`, with `fullHitPoints` and `fullSpellPoints`, takes the herb or
// potion `item` at `now`; false if it is none.
bool drink(const PotionRules& rules, int item, Character& character, int fullHitPoints, int fullSpellPoints,
           std::int64_t now, std::int64_t ticksPerMinute);

// `item` as it mixes: any empty bottle is the empty bottle.
[[nodiscard]] int mixedAs(const PotionRules& rules, int item) noexcept;
// Whether `held` may be poured into `target` (as mixedAs): both of those
// that mix, what is held no empty bottle.
[[nodiscard]] bool mayMix(const PotionRules& rules, int held, int target) noexcept;

// The items `mishap` breaks of all `character` carries and wears.
void breakByMishap(const PotionRules& rules, const PotionRules::Mishap& mishap, Character& character,
                   const Random& random);

} // namespace mm6r::rules
