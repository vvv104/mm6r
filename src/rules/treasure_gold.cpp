#include "mm6r/rules/treasure_gold.h"

#include <nlohmann/json.hpp>

#include <format>
#include <string>

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<TreasureGold> parseTreasureGold(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    TreasureGold out;
    const auto entry = root.find("treasureGold");
    if (entry == root.end()) {
        return out;
    }
    const auto where = std::format("{}: treasureGold", source);
    if (!entry->is_array()) {
        return makeError("an array is required", where);
    }
    for (const auto& level : *entry) {
        const auto least = level.find("least");
        const auto most = level.find("most");
        const auto item = level.find("item");
        if (!level.is_object() || least == level.end() || !least->is_number_integer() ||
            most == level.end() || !most->is_number_integer() || item == level.end() ||
            !item->is_number_unsigned()) {
            return makeError("least, most and item are required", where);
        }
        out.levels.push_back(
            {.least = least->get<int>(), .most = most->get<int>(), .item = item->get<std::uint32_t>()});
    }
    return out;
}

std::optional<std::uint32_t> goldPile(const TreasureGold& rules, std::int64_t gold) {
    if (gold <= 0 || rules.levels.empty()) {
        return std::nullopt;
    }
    std::uint32_t item = rules.levels.front().item;
    for (const auto& level : rules.levels) {
        if (gold >= level.least) {
            item = level.item;
        }
    }
    return item;
}

} // namespace mm6r::rules
