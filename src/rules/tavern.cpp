#include "mm6r/rules/tavern.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <string>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

// A multiplier as the exe keeps it, a float (2DEvents.txt read into one).
float stored(double multiplier) noexcept {
    return static_cast<float>(multiplier);
}

// The statistics a drink raises, by its roll of seven: in the order of
// saves (Speed before Accuracy).
constexpr std::array<Statistic, 7> kRaised = {
    Statistic::Might, Statistic::Intellect, Statistic::Personality, Statistic::Endurance,
    Statistic::Speed, Statistic::Accuracy,  Statistic::Luck};

} // namespace

int roomPrice(const TavernRules& rules, const TradeRules& trade, double multiplier, int discount) noexcept {
    const double m = stored(multiplier);
    return servicePrice(trade, static_cast<int>(m * m * rules.room), discount);
}

int foodPrice(const TavernRules& rules, const TradeRules& trade, double multiplier, int discount) noexcept {
    const double m = stored(multiplier);
    return servicePrice(trade, static_cast<int>(m * m * m * rules.food), discount);
}

int foodDays(double multiplier) noexcept {
    return static_cast<int>(stored(multiplier));
}

bool fillsPacks(int food, double multiplier) noexcept {
    return static_cast<float>(food) < stored(multiplier);
}

Drink drink(const TavernRules& rules, const Random& random) {
    Drink out;
    if (random(2) == 1) {
        out.strong = true;
        out.drunk = random(3) == 1;
        return out;
    }
    if (random(4) == 1) {
        out.statistic = kRaised.at(random(kRaised.size()));
        const int span = rules.gain[1] - rules.gain[0] + 1;
        out.gain = rules.gain[0] + static_cast<int>(random(static_cast<std::size_t>(span)));
    }
    return out;
}

Result<TavernRules> parseTavernRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    TavernRules out;
    const auto entry = root.find("tavern");
    if (entry == root.end()) {
        return out;
    }
    const auto at = [&](std::string_view field) { return std::format("{}: tavern.{}", source, field); };
    if (!entry->is_object()) {
        return makeError("an object is required", std::format("{}: tavern", source));
    }
    for (const auto& [name, field] : {std::pair{"room", &out.room}, std::pair{"food", &out.food}}) {
        const auto value = entry->find(name);
        if (value == entry->end() || !value->is_number()) {
            return makeError("a number is required", at(name));
        }
        *field = value->get<double>();
    }
    const auto drink = entry->find("drink");
    if (drink == entry->end() || !drink->is_object() || !drink->contains("cost") ||
        !(*drink)["cost"].is_number_unsigned() || !drink->contains("drunk") ||
        !(*drink)["drunk"].is_number_unsigned() || !drink->contains("gain") || !(*drink)["gain"].is_array() ||
        (*drink)["gain"].size() != 2 || !(*drink)["gain"][0].is_number_integer() ||
        !(*drink)["gain"][1].is_number_integer() ||
        (*drink)["gain"][0].get<int>() > (*drink)["gain"][1].get<int>()) {
        return makeError("cost, drunk and gain (least, most) are required", at("drink"));
    }
    out.drinkCost = (*drink)["cost"].get<int>();
    out.drunk = (*drink)["drunk"].get<std::size_t>();
    out.gain = {(*drink)["gain"][0].get<int>(), (*drink)["gain"][1].get<int>()};
    const auto tip = entry->find("tip");
    if (tip == entry->end() || !tip->is_object() || !tip->contains("cost") ||
        !(*tip)["cost"].is_number_unsigned() || !tip->contains("firstHouse") ||
        !(*tip)["firstHouse"].is_number_unsigned() || !tip->contains("houses") ||
        !(*tip)["houses"].is_number_unsigned()) {
        return makeError("cost, firstHouse and houses are required", at("tip"));
    }
    out.tipCost = (*tip)["cost"].get<int>();
    out.firstTavern = (*tip)["firstHouse"].get<std::uint32_t>();
    out.taverns = (*tip)["houses"].get<std::size_t>();
    return out;
}

std::optional<std::size_t> tavernOf(const TavernRules& rules, std::uint32_t house) noexcept {
    if (house < rules.firstTavern || house - rules.firstTavern >= rules.taverns) {
        return std::nullopt;
    }
    return house - rules.firstTavern;
}

bool bitSet(std::span<const std::uint8_t> bits, std::size_t index) noexcept {
    return index / 8 < bits.size() && (bits[index / 8] & (0x80U >> (index % 8))) != 0;
}

void setBit(std::span<std::uint8_t> bits, std::size_t index) noexcept {
    if (index / 8 < bits.size()) {
        bits[index / 8] = static_cast<std::uint8_t>(bits[index / 8] | (0x80U >> (index % 8)));
    }
}

std::optional<std::size_t> pickTip(std::span<const int> maps, int map,
                                   const std::function<std::size_t(std::size_t)>& random) {
    const auto count = [&](int m) { return static_cast<std::size_t>(std::ranges::count(maps, m)); };
    if (count(map) == 0) {
        map = 1;
    }
    const auto first = std::ranges::find(maps, map);
    if (first == maps.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(first - maps.begin()) + random(count(map));
}

Result<TavernRules> loadTavernRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseTavernRules(text.value(), file.generic_string());
}

} // namespace mm6r::rules
