#include "mm6r/rules/monster_card.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <format>
#include <string>
#include <tuple>

namespace mm6r::rules {

using core::makeError;
using core::Result;

int MonsterCardRules::liftOf(std::uint32_t kind) const {
    if (kind == 0 || kindsPerFamily <= 0) {
        return 0;
    }
    const auto family = static_cast<std::size_t>((kind - 1) / static_cast<std::uint32_t>(kindsPerFamily));
    return family < familyLift.size() ? familyLift[family] : 0;
}

Result<MonsterCardRules> parseMonsterCard(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    MonsterCardRules out;
    const auto entry = root.find("monsterCard");
    if (entry == root.end()) {
        return out;
    }
    const auto where = std::format("{}: monsterCard", source);
    if (!entry->is_object()) {
        return makeError("an object is required", where);
    }
    for (const auto& [name, field, least] :
         {std::tuple{"kindsPerFamily", &out.kindsPerFamily, 1},
          std::tuple{"firstFidget", &out.firstFidget, 0},
          std::tuple{"firstFidgetSpread", &out.firstFidgetSpread, 1}, std::tuple{"stand", &out.stand, 0},
          std::tuple{"standSpread", &out.standSpread, 1},
          std::tuple{"attackPercent", &out.attackPercent, 0}}) {
        const auto value = entry->find(name);
        if (value == entry->end() || !value->is_number_integer() || value->get<int>() < least) {
            return makeError(std::format("a whole number from {} is required", least),
                             std::format("{}.{}", where, name));
        }
        *field = value->get<int>();
    }
    const auto item = entry->find("hitPointsItem");
    if (item == entry->end() || !item->is_number_integer()) {
        return makeError("hitPointsItem is required", where);
    }
    out.hitPointsItem = item->get<std::int32_t>();
    const auto lift = entry->find("familyLift");
    if (lift == entry->end() || !lift->is_array() ||
        !std::ranges::all_of(*lift, [](const nlohmann::json& value) { return value.is_number_integer(); })) {
        return makeError("an array of whole numbers is required", where + ".familyLift");
    }
    out.familyLift = lift->get<std::vector<int>>();
    return out;
}

} // namespace mm6r::rules
