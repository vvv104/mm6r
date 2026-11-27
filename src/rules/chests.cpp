#include "mm6r/rules/chests.h"

#include <nlohmann/json.hpp>

#include <format>
#include <string>
#include <type_traits>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<ChestRules> parseChestRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto entry = root.find("chests");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", std::format("{}: chests", source));
    }
    const auto& c = *entry;
    std::string missing;
    const auto integer = [&](const char* pointer, auto& out) {
        const nlohmann::json::json_pointer at(pointer);
        if (!c.contains(at) || !c.at(at).is_number_integer()) {
            missing = missing.empty() ? pointer : missing;
            return;
        }
        out = c.at(at).get<std::remove_reference_t<decltype(out)>>();
    };
    ChestRules out;
    integer("/nothing", out.nothingBelow);
    integer("/gold", out.goldBelow);
    integer("/extraRolls", out.extraRolls);
    integer("/grid/0", out.columns);
    integer("/grid/1", out.rows);
    integer("/wands/items/0", out.firstWand);
    integer("/wands/items/1", out.lastWand);
    integer("/wands/charges/0", out.wandCharges[0]);
    integer("/wands/charges/1", out.wandCharges[1]);
    if (const nlohmann::json::json_pointer at("/gridAt"); c.contains(at) && c.at(at).is_array()) {
        for (const auto& corner : c.at(at)) {
            if (!corner.is_array() || corner.size() != 2 || !corner[0].is_number_integer() ||
                !corner[1].is_number_integer()) {
                missing = missing.empty() ? "/gridAt" : missing;
                break;
            }
            out.gridAt.push_back({corner[0].get<int>(), corner[1].get<int>()});
        }
    } else {
        missing = missing.empty() ? "/gridAt" : missing;
    }
    if (!missing.empty()) {
        return makeError("a field is missing or of the wrong kind",
                         std::format("{}: chests{}", source, missing));
    }
    if (out.columns <= 0 || out.rows <= 0 || out.extraRolls <= 0 || out.wandCharges[0] > out.wandCharges[1]) {
        return makeError("a grid, rolls and charges are required", std::format("{}: chests", source));
    }
    return out;
}

Result<ChestRules> loadChestRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseChestRules(text.value(), file.generic_string());
}

Find findOf(const ChestRules& rules, std::size_t percent) noexcept {
    const auto value = static_cast<int>(percent);
    if (value < rules.nothingBelow) {
        return Find::Nothing;
    }
    return value < rules.goldBelow ? Find::Gold : Find::Item;
}

std::optional<CharacterItem> goldOf(const TreasureGold& gold, int level, const ChestRandom& random) {
    if (level < 1 || static_cast<std::size_t>(level) > gold.levels.size()) {
        return std::nullopt;
    }
    const auto& of = gold.levels[static_cast<std::size_t>(level) - 1];
    const auto span = static_cast<std::size_t>(of.most - of.least) + 1;
    const auto amount = of.least + static_cast<int>(random(span));
    return CharacterItem{
        .number = static_cast<std::int32_t>(of.item), .special = amount, .flags = kIdentified};
}

std::vector<std::size_t> cellOrder(std::size_t cells, const ChestRandom& random) {
    std::vector<std::size_t> order(cells, 0);
    for (std::size_t k = 0; k < cells; ++k) {
        std::size_t at = random(cells);
        while (order[at] != 0) {
            at = (at + 1) % cells;
        }
        order[at] = k;
    }
    return order;
}

void chargeWand(const ChestRules& rules, CharacterItem& item, const ChestRandom& random) {
    if (item.number >= rules.firstWand && item.number <= rules.lastWand && item.charges == 0) {
        const auto span = static_cast<std::size_t>(rules.wandCharges[1] - rules.wandCharges[0]) + 1;
        item.charges = rules.wandCharges[0] + static_cast<int>(random(span));
    }
}

} // namespace mm6r::rules
