#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

// What temples heal and ask (08): facts of the exe (ADR-0013), the
// `temples` object of a rules file such as rules/mm6.json. Conditions are
// by their index in the order of saves (rules::Character::conditions).
struct TempleRules {
    // The price of healing: the worst condition (the highest index set) from
    // `from` on is paid × `factor` by the day it began; a lighter one × 1 by
    // the latest day any of those below the first `from` began.
    struct Severity {
        std::size_t from = 0;
        int factor = 0;
    };
    std::vector<Severity> severities; // the heaviest first
    // The temples that heal anything; the others offer nothing while
    // `refusedWhile` is set.
    std::vector<std::uint32_t> healsEverything;
    std::size_t refusedWhile = 0;
    // What a temple leaves as it is (and HP and SP with it, while it is).
    std::map<std::uint32_t, std::vector<std::size_t>> keeps;
    // The temples that heal what is below what they keep, even while that is
    // set (the exe's own way: a condition just below the first kept one
    // counts only while that one is not set).
    std::vector<std::uint32_t> healsBeside;
    // A donation costs the multiplier and raises the party's reputation by
    // `reputation`, to `reputationUpTo`; at the temples of `lowers` it is
    // lowered by `by` instead, while above `above`.
    int reputation = 0;
    int reputationUpTo = 0;
    struct Lowering {
        int by = 0;
        int above = 0;
    };
    std::map<std::uint32_t, Lowering> lowers;
};

[[nodiscard]] core::Result<TempleRules> parseTempleRules(std::string_view json, std::string_view source);
[[nodiscard]] core::Result<TempleRules> loadTempleRules(const std::filesystem::path& file);

// The worst condition of `character`: the highest index set; kConditions if none.
[[nodiscard]] std::size_t worstCondition(const Character& character) noexcept;

// What healing `character` costs at a temple of `multiplier`, at least 1.
// The day of a condition is the one of the game's ticks it began at
// (GameClock: 256 a minute), 1 to 7.
[[nodiscard]] int healPrice(const TempleRules& rules, const Character& character, double multiplier) noexcept;

// Whether the temple `house` offers to heal `character`, whose full HP and
// SP are `fullHitPoints`, `fullSpellPoints`.
[[nodiscard]] bool offersHealing(const TempleRules& rules, std::uint32_t house, const Character& character,
                                 int fullHitPoints, int fullSpellPoints) noexcept;

// Heals `character` at the temple `house` at once (read from the exe):
// every condition but those it keeps, then HP and SP to full, as full as
// they are without those conditions (`fullPoints`: HP and SP), unless one
// it keeps is set.
void heal(const TempleRules& rules, std::uint32_t house, Character& character,
          const std::function<std::pair<int, int>(const Character&)>& fullPoints);

// What a donation costs at a temple of `multiplier`.
[[nodiscard]] int donationPrice(double multiplier) noexcept;

// The party's reputation after a donation at the temple `house`.
[[nodiscard]] int donatedReputation(const TempleRules& rules, std::uint32_t house, int reputation) noexcept;

} // namespace mm6r::rules
