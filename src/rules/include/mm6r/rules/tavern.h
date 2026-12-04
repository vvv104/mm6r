#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/item_generation.h"
#include "mm6r/rules/trade.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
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
    // A tip to the barkeep costs `tipCost`, told only where the party had a
    // drink; the taverns are the `taverns` houses from `firstTavern`
    // (2DEvents.txt), each with a bit of whether the party drank there and
    // the tip it was told there, kept with the party.
    int tipCost = 0;
    std::uint32_t firstTavern = 0;
    std::size_t taverns = 0;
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

// The tavern `house` is among the rules' taverns, from 0; nullopt if not one.
[[nodiscard]] std::optional<std::size_t> tavernOf(const TavernRules& rules, std::uint32_t house) noexcept;
// Whether bit `index` of `bits` is set, and setting it (the high bit of a
// byte first, as the exe keeps them).
[[nodiscard]] bool bitSet(std::span<const std::uint8_t> bits, std::size_t index) noexcept;
void setBit(std::span<std::uint8_t> bits, std::size_t index) noexcept;
// The barkeep's tip (read from the exe): of the news items whose maps are
// `maps` (NPCNews.txt in order), those of `map`, else of map 1: the first of
// them plus `random`(how many); nullopt if there are none.
[[nodiscard]] std::optional<std::size_t> pickTip(std::span<const int> maps, int map,
                                                 const std::function<std::size_t(std::size_t)>& random);

// What a drink does, by `random`, as the exe rolls it.
struct Drink {
    bool strong = false; // the half of the drinks that may make drunk (the drinker reacts so)
    bool drunk = false;
    std::optional<Statistic> statistic; // raised
    int gain = 0;
};
[[nodiscard]] Drink drink(const TavernRules& rules, const Random& random);

} // namespace mm6r::rules
