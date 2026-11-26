#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/item_generation.h"
#include "mm6r/rules/trade.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string_view>

namespace mm6r::rules {

// What taverns ask and give (08): facts of the exe (ADR-0013), the `tavern`
// object of a rules file such as rules/mm6.json. A room costs `room` × the
// multiplier², food `food` × the multiplier³, each less the Merchant
// discount but never below a third (TradeRules::serviceFloorDivisor); the
// packs are filled to the multiplier in days while below it. A drink costs
// `drinkCost`: half the time it may make one drunk (`drunk`, a condition by
// its index in saves) one time in three; else one time in four it raises a
// statistic by `gain` (least, most).
struct TavernRules {
    double room = 0.0;
    double food = 0.0;
    int drinkCost = 0;
    std::size_t drunk = 0;
    std::array<int, 2> gain{};
};

[[nodiscard]] core::Result<TavernRules> parseTavernRules(std::string_view json, std::string_view source);
[[nodiscard]] core::Result<TavernRules> loadTavernRules(const std::filesystem::path& file);

[[nodiscard]] int roomPrice(const TavernRules& rules, const TradeRules& trade, double multiplier,
                            int discount) noexcept;
[[nodiscard]] int foodPrice(const TavernRules& rules, const TradeRules& trade, double multiplier,
                            int discount) noexcept;
// The days of food the packs are filled to, and whether they would be.
[[nodiscard]] int foodDays(double multiplier) noexcept;
[[nodiscard]] bool fillsPacks(int food, double multiplier) noexcept;

// What a drink does, by `random`, as the exe rolls it.
struct Drink {
    bool drunk = false;
    std::optional<Statistic> statistic; // raised
    int gain = 0;
};
[[nodiscard]] Drink drink(const TavernRules& rules, const Random& random);

} // namespace mm6r::rules
