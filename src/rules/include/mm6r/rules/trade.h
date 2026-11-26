#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::rules {

// Prices of shops, guilds, training halls and teachers (08): mechanics facts
// of the exe, measured in the original; the `trade`, `training` and
// `teachers` objects of a rules file such as rules/mm6.json. The multiplier
// of a house is its column of 2DEvents.txt.
struct TradeRules {
    // The discount of a character with the Merchant skill, in percent: `base`
    // + its level × `perLevel` of its mastery (Basic, Expert, Master); none
    // without the skill.
    int merchantBase = 0;
    std::array<int, 3> merchantPerLevel{};
    // The levels hired NPCs of a profession (npcprof.txt, by its number) add
    // to the Merchant skill of every character, each profession once; the
    // factor of Basic applies to one without the skill (read from the exe).
    std::vector<std::pair<std::uint32_t, int>> merchantHirelings;
    // A standard bonus of an item adds its strength × this to its value.
    int bonusValuePerStrength = 0;
    // A shop pays value / (its multiplier + `saleMultiplierAdd`) + value ×
    // the discount / 100; a general store that divided by
    // `generalStoreSaleDivisor`; never less than `minimumSale`.
    double saleMultiplierAdd = 0.0;
    int generalStoreSaleDivisor = 1;
    int minimumSale = 0;
    // Repairing costs value / (`repairFrom` - the multiplier) (read from the
    // exe; measured: 600, 150 and 60 for 133, 33 and 13 at an armor shop of 1.5).
    double repairFrom = 0.0;
    // Identifying costs the multiplier × `identifyPerMultiplier`.
    int identifyPerMultiplier = 0;
    // Merchant lowers the price of a service (repair, identifying, training)
    // never below the price / `serviceFloorDivisor`.
    int serviceFloorDivisor = 1;
    // Training from level L needs `trainingExperience` × L(L+1)/2 experience
    // in all and gives `skillPointsBase` + the new level / `skillPointsPerLevels`.
    std::int64_t trainingExperience = 0;
    // Training costs this, by the tier of the class, × the multiplier × the level.
    std::array<int, 3> trainingCostByTier{};
    int skillPointsBase = 0;
    int skillPointsPerLevels = 1;
    // A teacher makes a skill Expert from this level on, for the gold of the
    // skill (by its key; only those measured).
    int expertLevel = 0;
    std::vector<std::pair<std::string, int>> expertCosts;
    // The topics of teachers (npctopic.txt) the game answers itself: from
    // `firstTeacherTopic` on, two a skill of `teacherSkills` (Expert, Master).
    std::uint32_t firstTeacherTopic = 0;
    std::vector<std::string> teacherSkills;
};

// The Merchant discount of a character whose Merchant skill is `merchant`,
// with the hired NPCs of professions `hired`: none when its level and theirs
// add up to nothing.
[[nodiscard]] int merchantDiscount(const TradeRules& rules, SkillLevel merchant,
                                   std::span<const std::uint32_t> hired = {}) noexcept;

// The value of an item of `baseValue` (ITEMS.TXT) with a standard bonus of
// `bonusStrength` (0: none).
[[nodiscard]] int itemValue(const TradeRules& rules, int baseValue, int bonusStrength) noexcept;

// What a shop (or guild) of `multiplier` asks for an item of `value` from a
// character of `discount`: value × multiplier, rounded down, less the
// discount, rounded down, but never less than the value.
[[nodiscard]] int buyPrice(int value, double multiplier, int discount) noexcept;

// What a shop of `multiplier` pays for an item of `value`.
// value / (multiplier + 2), rounded down, + value × discount / 100, rounded
// down, never more than the value; a general store halves it; at least 1.
[[nodiscard]] int salePrice(const TradeRules& rules, int value, double multiplier, int discount,
                            bool generalStore) noexcept;
// What a shop of `multiplier` asks to repair an item of `value`, rounded down.
[[nodiscard]] int repairPrice(const TradeRules& rules, int value, double multiplier, int discount) noexcept;

// What a shop of `multiplier` asks a character of `discount` to identify an item.
[[nodiscard]] int identifyPrice(const TradeRules& rules, double multiplier, int discount) noexcept;

// What a hall of `multiplier` asks to train a character of class tier `tier`
// (0 to 2) and `discount` from `level`.
[[nodiscard]] int trainingCost(const TradeRules& rules, int tier, int level, double multiplier,
                               int discount) noexcept;

// The experience a character needs in all to train from `level`.
[[nodiscard]] std::int64_t experienceToTrain(const TradeRules& rules, int level) noexcept;

// The skill points a character gets for training to `newLevel`.
[[nodiscard]] int skillPointsForLevel(const TradeRules& rules, int newLevel) noexcept;

// What a teacher asks to make `skill` Expert; nullopt if not known.
[[nodiscard]] std::optional<int> expertCost(const TradeRules& rules, std::string_view skill) noexcept;

// The level a hall trains up to, from the note of its row in 2DEvents.txt
// ("Max level = 15"); nullopt for none ("No Max") or a note without a number.
[[nodiscard]] std::optional<int> hallMaximumLevel(std::string_view note);

// What a hall offers a character: training to `level` for `cost`, or not
// yet (`missingExperience` more needed), or no more (at the hall's maximum).
struct TrainingOffer {
    enum class Kind : std::uint8_t { Train, NeedExperience, AtMaximum };
    Kind kind = Kind::Train;
    int level = 0;
    int cost = 0;
    std::int64_t missingExperience = 0;
};
[[nodiscard]] TrainingOffer trainingOffer(const TradeRules& rules, const Character& character,
                                          double multiplier, std::optional<int> maximumLevel, int discount);

// Trains `character` a level: its level and the skill points of the new one
// (the gold, hit and spell points are the caller's).
void train(const TradeRules& rules, Character& character);

// What a teacher's topic teaches: a skill (its key) to a mastery.
struct TeacherTopic {
    std::string_view skill;
    Mastery mastery = Mastery::Expert;
};
[[nodiscard]] std::optional<TeacherTopic> teacherTopic(const TradeRules& rules, std::uint32_t event) noexcept;

// What a teacher answers a character whose skill is `current`: teaching for
// `cost`, or the skill unknown, its level too low, the mastery had, or what
// is not measured yet (Master; the price of a skill not measured).
struct TeacherOffer {
    enum class Kind : std::uint8_t { Teach, NoSkill, NotReady, Already, NotKnown };
    Kind kind = Kind::NotKnown;
    int cost = 0;
};
[[nodiscard]] TeacherOffer teacherOffer(const TradeRules& rules, SkillLevel current,
                                        TeacherTopic topic) noexcept;

// Reads `trade`, `training` and `teachers` from the text of a rules file;
// every field is required. `source` names the file in errors.
[[nodiscard]] core::Result<TradeRules> parseTradeRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
