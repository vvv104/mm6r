#include "mm6r/rules/spawn.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <format>
#include <type_traits>

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<SpawnRules> parseSpawnRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    SpawnRules out;
    const auto entry = root.find("spawn");
    if (entry == root.end()) {
        return out;
    }
    const auto where = std::format("{}: spawn", source);
    const auto number = [&](const char* key, auto& into) {
        const auto found = entry->find(key);
        if (found == entry->end() || !found->is_number_unsigned()) {
            return false;
        }
        into = found->get<std::remove_reference_t<decltype(into)>>();
        return true;
    };
    const auto letters = entry->is_object() ? entry->find("letters") : entry->end();
    const auto variants = entry->is_object() ? entry->find("variants") : entry->end();
    if (!entry->is_object() || letters == entry->end() || !letters->is_string() || variants == entry->end() ||
        !variants->is_array() || !number("fixedFrom", out.fixedFrom) ||
        !number("ringIndoors", out.ringIndoors) || !number("ringOutdoors", out.ringOutdoors) ||
        !number("angleUnits", out.angleUnits) || !number("floorReach", out.floorReach) ||
        !number("most", out.most)) {
        return makeError(
            "fixedFrom, letters, variants, the rings, angleUnits, floorReach and most are required", where);
    }
    out.letters = letters->get<std::string>();
    if (const auto kinds = entry->find("itemKinds"); kinds != entry->end()) {
        if (!kinds->is_array() || kinds->size() != 2 || !(*kinds)[0].is_number_unsigned() ||
            !(*kinds)[1].is_number_unsigned()) {
            return makeError("the first and the last kind of item are required", where + ".itemKinds");
        }
        out.itemKinds = {(*kinds)[0].get<int>(), (*kinds)[1].get<int>()};
    }
    for (const auto& row : *variants) {
        if (!row.is_array() || row.size() != 2 || !row[0].is_number_unsigned() ||
            !row[1].is_number_unsigned()) {
            return makeError("each variant row is two percents", where + ".variants");
        }
        out.variants.push_back({row[0].get<int>(), row[1].get<int>()});
    }
    if (out.letters.size() < 3 || out.variants.empty() || out.fixedFrom < 1 || out.angleUnits < 1) {
        return makeError("three letters, a variant row, fixedFrom and angleUnits of 1 or more are required",
                         where);
    }
    return out;
}

std::vector<std::string> spawnNames(const SpawnRules& rules, const data::MapStats::Map& map, int index,
                                    const Random& random, int many) {
    const int monsters = static_cast<int>(map.monsters.size());
    if (index < 1) {
        return {};
    }
    if (index >= rules.fixedFrom) {
        const int fixed = index - rules.fixedFrom;
        const auto letter = static_cast<std::size_t>(fixed / monsters);
        if (letter >= rules.letters.size()) {
            return {};
        }
        return std::vector<std::string>(static_cast<std::size_t>(std::max(many, 1)),
                                        map.monsters.at(static_cast<std::size_t>(fixed % monsters)).picture +
                                            rules.letters[letter]);
    }
    if (index > monsters) {
        return {};
    }
    const auto& monster = map.monsters.at(static_cast<std::size_t>(index - 1));
    const int spread = std::max(monster.most - monster.least, 0) + 1;
    const int count =
        many > 0 ? many : monster.least + static_cast<int>(random(static_cast<std::size_t>(spread)));
    const int difficulty = std::min(monster.difficulty, static_cast<int>(rules.variants.size()));
    std::vector<std::string> names;
    for (int i = 0; i < count; ++i) {
        if (difficulty <= 0) {
            names.push_back(monster.picture);
            continue;
        }
        constexpr std::size_t kHundred = 100;
        const auto& row = rules.variants.at(static_cast<std::size_t>(difficulty - 1));
        const int roll = static_cast<int>(random(kHundred));
        std::size_t letter = 0;
        if (roll >= row[0]) {
            letter = roll < row[0] + row[1] ? 1 : 2;
        }
        names.push_back(monster.picture + rules.letters[letter]);
    }
    return names;
}

} // namespace mm6r::rules
