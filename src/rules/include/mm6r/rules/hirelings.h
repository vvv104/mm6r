#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// What a hireling does once a day (read from the exe): under topic `topic`
// (npctopic.txt), `cures` every condition of everyone but those of `keeps`,
// fills the hit points (`heals`) and adds `food`.
struct HirelingAction {
    std::size_t topic = 0;
    bool heals = false;
    bool cures = false;
    std::vector<std::size_t> keeps;
    std::int32_t food = 0;
    // A spell cast for nothing on the party or on all its characters
    // (CastingRules::enchantments), with a spark over each face if it has
    // one; Town Portal opens its page and is neither.
    struct Spell {
        int number = 0;
        int mastery = 0;
        int power = 0;
        std::int64_t minutes = 0;
        std::string spark; // dsft.bin
    };
    std::optional<Spell> spell;
};

// Hirelings (08): facts of the exe (ADR-0013), the `hirelings` object of a
// rules file such as rules/mm6.json. One is hired for the join cost of their
// profession (npcprof.txt), but those of `freeProfessions` for nothing; each
// takes the join cost / `sharePerCost` percent (at least 1) of the gold the
// party finds.
struct HirelingRules {
    std::vector<std::uint32_t> freeProfessions;
    int sharePerCost = 0;
    // Hirelings of these professions add this percent to the gold found.
    std::map<std::uint32_t, int> goldBonus;
    // What hirelings of these professions add to every character.
    std::map<std::uint32_t, PartyBonuses> partyBonuses;
    // The days of a journey with hirelings (read from the exe): a walk over
    // a map's edge is set to the days of `walkSet` of one hired, then each
    // of `walkLess`, of the stables' (`firstBoatHouse` and on are boats')
    // `stableLess` and of the boats' `boatLess` takes its days off, to
    // `leastDays` at least.
    std::map<std::uint32_t, int> walkSet;
    std::map<std::uint32_t, int> walkLess;
    std::map<std::uint32_t, int> stableLess;
    std::map<std::uint32_t, int> boatLess;
    std::uint32_t firstBoatHouse = 0;
    int leastDays = 1;
    // What hirelings of these professions do once a day; food is made up to `mostFood`.
    std::map<std::uint32_t, HirelingAction> actions;
    std::int32_t mostFood = 0;
};

// A journey: over a map's edge on foot, by coach or by boat.
enum class JourneyKind : std::uint8_t { Walk, Stable, Boat };

[[nodiscard]] core::Result<HirelingRules> parseHirelingRules(std::string_view json, std::string_view source);
[[nodiscard]] core::Result<HirelingRules> loadHirelingRules(const std::filesystem::path& file);

// What hiring one of `profession` with `joinCost` costs.
[[nodiscard]] int hirePrice(const HirelingRules& rules, std::uint32_t profession, int joinCost) noexcept;

// The percent of found gold one of `joinCost` takes (%17 of their words).
[[nodiscard]] int goldPercent(const HirelingRules& rules, int joinCost) noexcept;

// What of `gold` found the hirelings of `joinCosts` take: the sum of their
// join costs / `sharePerCost` percent of it, at least 1 when any takes some.
[[nodiscard]] std::int64_t goldShare(const HirelingRules& rules, std::span<const int> joinCosts,
                                     std::int64_t gold) noexcept;

// The kind of the journeys of house `house` (2DEvents.txt): a stable's or a boat's.
[[nodiscard]] JourneyKind journeyKindOf(const HirelingRules& rules, std::uint32_t house) noexcept;
// The days a journey of `kind` of `days` takes with the hirelings of `professions`.
[[nodiscard]] int journeyDays(const HirelingRules& rules, JourneyKind kind, int days,
                              std::span<const std::uint32_t> professions) noexcept;

// Does `action` for the party; false, and nothing done, where it makes food
// and there is `mostFood` already. `fullHitPoints` are a character's, cured.
[[nodiscard]] bool act(const HirelingRules& rules, const HirelingAction& action,
                       std::span<Character> characters, std::int32_t& food,
                       const std::function<int(const Character&)>& fullHitPoints);

// What the hirelings of `professions` add to every character, together.
[[nodiscard]] PartyBonuses partyBonuses(const HirelingRules& rules,
                                        std::span<const std::uint32_t> professions) noexcept;

// The gold found with what the hirelings of `professions` add to it (read
// from the exe), before their share.
[[nodiscard]] std::int64_t foundGold(const HirelingRules& rules, std::span<const std::uint32_t> professions,
                                     std::int64_t gold) noexcept;

// A hireling's words with their fields filled: %01 the name, %17 the
// percent of gold taken.
[[nodiscard]] std::string hirelingWords(std::string_view words, std::string_view name, int percent);

} // namespace mm6r::rules
