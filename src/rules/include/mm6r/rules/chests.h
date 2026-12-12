#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/item_generation.h"
#include "mm6r/rules/treasure_gold.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// What chests hold and how it lies (08): facts of the exe (ADR-0013), the
// `chests` object of a rules file such as rules/mm6.json. A random slot of
// a treasure level makes a roll, and `extraRolls` more (a roll of that many);
// a roll of a hundred below `nothingBelow` is nothing, below `goldBelow` the
// level's gold (rules/treasure_gold.h), else a random item of the level. The
// grid is `columns` × `rows` at `gridAt` of its picture, the first slots as
// many as its cells shown; a
// wand (items `firstWand`..`lastWand`) without charges gets `wandCharges`.
// The level a random slot makes is not its own: `levels`, by the slot's
// level (from 1) and the map's treasure level (from 0, MapStats.txt), gives
// the least and most level, one between them made; one past the levels of
// items is an artifact (`unheldArtifact`).
struct ChestRules {
    int nothingBelow = 0;
    int goldBelow = 0;
    int extraRolls = 0;
    int columns = 0;
    int rows = 0;
    // Where the grid begins on the picture of each kind of chest (its
    // pixels; by DlvChest::type).
    std::vector<std::array<int, 2>> gridAt;
    std::int32_t firstWand = 0;
    std::int32_t lastWand = 0;
    std::array<int, 2> wandCharges{}; // least, most
    std::vector<std::vector<std::array<int, 2>>> levels;
    // A trapped chest (DlvChest::flags & `flag`; read from the exe), opened
    // by a click on it: the selected character disarms it when the value
    // of its Disarm Traps (disarmValue) + a roll of `disarmRoll` is more
    // than the map's Lock (MapStats.txt) × `lockTimes`; else one of
    // `bursts`, at random, goes off `toward` the party's eyes from the
    // middle of what was clicked (by a `nearDivisor`th of the way when
    // nearer), and the chest stays shut; either way it is a trap no more.
    // The burst's hurt, rolled once, `damage` + the map's Trap (D20's)
    // dice of `die`, of its harm kind, each character not avoiding it
    // (avoidsTrap) takes as much as trapShare leaves.
    struct Traps {
        std::uint16_t flag = 0;
        int disarmRoll = 0;
        int lockTimes = 0;
        // The level × these by mastery (Normal, Expert, Master; none as
        // Normal), after the doublings and the hirelings' additions.
        std::array<int, 3> disarmTimes{};
        std::vector<std::int32_t> doublingCloaks; // whole, worn as the cloak
        std::vector<std::int32_t> doublingHands;  // whole, in either hand
        std::vector<int> doublingSpecials;        // on anything whole worn
        std::map<std::uint32_t, int> hirelings;   // by profession, what it adds
        // Perception's level × these by mastery (Normal, Expert, Master): a
        // roll of it + `avoidAdd` of `avoidFrom` or more avoids the burst.
        std::array<int, 3> perceptionTimes{};
        int avoidAdd = 0;
        int avoidFrom = 0;
        struct Burst {
            std::uint16_t object = 0; // dobjlist.bin
            int harmKind = 0;
        };
        std::vector<Burst> bursts;
        std::uint32_t sound = 0; // as it goes off (dsounds.bin)
        float toward = 0.0f;
        float nearDivisor = 0.0f;
        int damage = 0;
        int die = 0;
        // The user's rule, not the exe's (all within 1024 of the burst):
        // the whole hurt within `fullWithin` of the eyes to the middle of
        // what was clicked, then (fullWithin / distance)², none from
        // `reachesWithin` on.
        float fullWithin = 0.0f;
        float reachesWithin = 0.0f;
    };
    std::optional<Traps> traps;
};

[[nodiscard]] core::Result<ChestRules> parseChestRules(std::string_view json, std::string_view source);
[[nodiscard]] core::Result<ChestRules> loadChestRules(const std::filesystem::path& file);

using ChestRandom = std::function<std::size_t(std::size_t)>; // 0 .. count - 1

// What a roll of a hundred finds.
enum class Find : std::uint8_t { Nothing, Gold, Item };
[[nodiscard]] Find findOf(const ChestRules& rules, std::size_t percent) noexcept;

// The gold of treasure level `level` (from 1): its pile with the amount in
// `special`, where the exe keeps it, identified; nullopt past the levels.
[[nodiscard]] std::optional<CharacterItem> goldOf(const TreasureGold& gold, int level,
                                                  const ChestRandom& random);

// The order the exe tries the `cells` of a chest in (read from the exe): for
// each k a random cell, on from it to the first that holds 0, k written
// there; the first k is 0, so its cell may be written again.
[[nodiscard]] std::vector<std::size_t> cellOrder(std::size_t cells, const ChestRandom& random);

// The level a random slot of level `slotLevel` makes in a map of treasure
// level `mapLevel` (`levels`); `slotLevel` itself past the table.
[[nodiscard]] int levelOf(const ChestRules& rules, int slotLevel, int mapLevel, const ChestRandom& random);

// An artifact of `artifacts` that none of `carried` is, at random (the
// exe's for a chest's slot of the artifacts' level); nullopt if all are.
[[nodiscard]] std::optional<CharacterItem> unheldArtifact(const ArtifactRules& artifacts,
                                                          std::span<const std::int32_t> carried,
                                                          const ChestRandom& random);

// A wand without charges gets them, as it is laid in a chest.
void chargeWand(const ChestRules& rules, CharacterItem& item, const ChestRandom& random);

// The value of a character's Disarm Traps `disarm` (ChestRules::Traps),
// with what it wears and the party's hirelings' `professions`.
[[nodiscard]] int disarmValue(const ChestRules::Traps& traps, SkillLevel disarm, const Character& character,
                              std::span<const std::uint32_t> professions);
// Whether `value` disarms a trap of a map whose Lock is `lock`: never at 0,
// without a roll.
[[nodiscard]] bool disarms(const ChestRules::Traps& traps, int value, int lock, const ChestRandom& random);
// Whether a character of Perception `perception`, its level more by `hired`
// (PartyBonuses::perception), avoids a burst: never at 0, without a roll.
[[nodiscard]] bool avoidsTrap(const ChestRules::Traps& traps, SkillLevel perception,
                              const ChestRandom& random, int hired = 0);
// The hurt of a burst of a map whose Trap is `dice`.
[[nodiscard]] int trapDamage(const ChestRules::Traps& traps, int dice, const ChestRandom& random);
// The share of it taken at `distance` from what was clicked.
[[nodiscard]] float trapShare(const ChestRules::Traps& traps, float distance) noexcept;

} // namespace mm6r::rules
