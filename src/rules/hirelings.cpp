#include "mm6r/rules/hirelings.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <format>
#include <numeric>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

int hirePrice(const HirelingRules& rules, std::uint32_t profession, int joinCost) noexcept {
    return std::ranges::find(rules.freeProfessions, profession) != rules.freeProfessions.end() ? 0 : joinCost;
}

int goldPercent(const HirelingRules& rules, int joinCost) noexcept {
    return std::max(1, joinCost / rules.sharePerCost);
}

std::int64_t goldShare(const HirelingRules& rules, std::span<const int> joinCosts,
                       std::int64_t gold) noexcept {
    const int sum = std::accumulate(joinCosts.begin(), joinCosts.end(), 0);
    if (sum == 0) {
        return 0;
    }
    return std::max<std::int64_t>(1, (sum / rules.sharePerCost) * gold / 100);
}

std::string hirelingWords(std::string_view words, std::string_view name, int percent) {
    std::string out;
    for (std::size_t at = 0; at < words.size(); ++at) {
        const auto field = words.substr(at, 3);
        if (field == "%01") {
            out += name;
        } else if (field == "%17") {
            out += std::to_string(percent);
        } else {
            out += words[at];
            continue;
        }
        at += 2;
    }
    return out;
}

Result<HirelingRules> parseHirelingRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    HirelingRules out;
    const auto entry = root.find("hirelings");
    if (entry == root.end()) {
        return out;
    }
    const auto at = std::format("{}: hirelings", source);
    if (!entry->is_object()) {
        return makeError("an object is required", at);
    }
    const auto free = entry->find("freeProfessions");
    if (free == entry->end() || !free->is_array()) {
        return makeError("an array of professions is required", at + ".freeProfessions");
    }
    for (const auto& profession : *free) {
        if (!profession.is_number_unsigned()) {
            return makeError("an array of professions is required", at + ".freeProfessions");
        }
        out.freeProfessions.push_back(profession.get<std::uint32_t>());
    }
    const auto share = entry->find("sharePerCost");
    if (share == entry->end() || !share->is_number_integer() || share->get<int>() < 1) {
        return makeError("a whole number from 1 is required", at + ".sharePerCost");
    }
    out.sharePerCost = share->get<int>();
    const auto bonus = entry->find("goldBonus");
    if (bonus == entry->end() || !bonus->is_object()) {
        return makeError("an object of professions is required", at + ".goldBonus");
    }
    for (const auto& [key, percent] : bonus->items()) {
        std::uint32_t profession = 0;
        const auto* end = key.data() + key.size();
        if (std::from_chars(key.data(), end, profession).ptr != end || !percent.is_number_integer()) {
            return makeError("an object of professions is required", at + ".goldBonus");
        }
        out.goldBonus.emplace(profession, percent.get<int>());
    }
    return out;
}

std::int64_t foundGold(const HirelingRules& rules, std::span<const std::uint32_t> professions,
                       std::int64_t gold) noexcept {
    int percent = 0;
    for (const auto profession : professions) {
        if (const auto found = rules.goldBonus.find(profession); found != rules.goldBonus.end()) {
            percent += found->second;
        }
    }
    return gold + (gold * percent / 100);
}

Result<HirelingRules> loadHirelingRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseHirelingRules(text.value(), file.generic_string());
}

} // namespace mm6r::rules
