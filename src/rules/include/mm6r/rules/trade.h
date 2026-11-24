#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/classes.h"

#include <array>
#include <cstdint>
#include <optional>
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
    // A standard bonus of an item adds its strength × this to its value.
    int bonusValuePerStrength = 0;
    // A shop pays value / (its multiplier + `saleMultiplierAdd`) + value ×
    // the discount / 100; a general store that divided by
    // `generalStoreSaleDivisor`; never less than `minimumSale`.
    double saleMultiplierAdd = 0.0;
    int generalStoreSaleDivisor = 1;
    int minimumSale = 0;
    // Training from level L needs `trainingExperience` × L(L+1)/2 experience
    // in all and gives `skillPointsBase` + the new level / `skillPointsPerLevels`.
    std::int64_t trainingExperience = 0;
    int skillPointsBase = 0;
    int skillPointsPerLevels = 1;
    // A teacher makes a skill Expert from this level on, for the gold of the
    // skill (by its key; only those measured).
    int expertLevel = 0;
    std::vector<std::pair<std::string, int>> expertCosts;
};

// The Merchant discount of a character whose Merchant skill is `merchant`.
[[nodiscard]] int merchantDiscount(const TradeRules& rules, SkillLevel merchant) noexcept;

// The value of an item of `baseValue` (ITEMS.TXT) with a standard bonus of
// `bonusStrength` (0: none).
[[nodiscard]] int itemValue(const TradeRules& rules, int baseValue, int bonusStrength) noexcept;

// What a shop (or guild) of `multiplier` asks for an item of `value` from a
// character of `discount`: value × multiplier, rounded down, less the
// discount, rounded down, but never less than the value.
[[nodiscard]] int buyPrice(int value, double multiplier, int discount) noexcept;

// What a shop of `multiplier` pays for an item of `value`.
[[nodiscard]] int salePrice(const TradeRules& rules, int value, double multiplier, int discount,
                            bool generalStore) noexcept;

// What a hall of `multiplier` asks to train a character of `discount` from `level`.
[[nodiscard]] int trainingCost(int level, double multiplier, int discount) noexcept;

// The experience a character needs in all to train from `level`.
[[nodiscard]] std::int64_t experienceToTrain(const TradeRules& rules, int level) noexcept;

// The skill points a character gets for training to `newLevel`.
[[nodiscard]] int skillPointsForLevel(const TradeRules& rules, int newLevel) noexcept;

// What a teacher asks to make `skill` Expert; nullopt if not known.
[[nodiscard]] std::optional<int> expertCost(const TradeRules& rules, std::string_view skill) noexcept;

// Reads `trade`, `training` and `teachers` from the text of a rules file;
// every field is required. `source` names the file in errors.
[[nodiscard]] core::Result<TradeRules> parseTradeRules(std::string_view json, std::string_view source);

} // namespace mm6r::rules
