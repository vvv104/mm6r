#include "mm6r/rules/bounties.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>

namespace mm6r::rules {

core::Result<BountyRules> parseBounties(std::string_view json, std::string_view source) {
    const auto where = std::format("{}: bounties", source);
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (!root.is_object() || !root.contains("bounties")) {
        return core::makeError("an object is required", where);
    }
    BountyRules out;
    try {
        const auto& b = root.at("bounties");
        out.topic = b.at("topic").get<std::uint32_t>();
        out.firstHouse = b.at("firstHouse").get<std::uint32_t>();
        out.kinds = b.at("kinds").get<int>();
        out.never = b.at("never").get<std::vector<std::pair<int, int>>>();
        out.goldPerLevel = b.at("goldPerLevel").get<int>();
        out.award = b.at("award").get<std::int32_t>();
        out.huntText = b.at("huntText").get<std::size_t>();
        out.paidText = b.at("paidText").get<std::size_t>();
        out.goneText = b.at("goneText").get<std::size_t>();
    } catch (const nlohmann::json::exception& e) {
        return core::makeError(std::format("does not read: {}", e.what()), where);
    }
    return out;
}

std::pair<BountyAnswer, int> askBounty(const BountyRules& rules, Bounty& bounty, std::int64_t now,
                                       std::int64_t month, const Random& random) {
    if (bounty.until < now) {
        std::vector<int> kinds;
        for (int kind = 1; kind <= rules.kinds; ++kind) {
            if (std::ranges::none_of(rules.never, [kind](const std::pair<int, int>& range) {
                    return kind >= range.first && kind <= range.second;
                })) {
                kinds.push_back(kind);
            }
        }
        bounty = {.until = ((now / month) + 1) * month,
                  .kind = kinds.empty() ? 0 : kinds.at(random(kinds.size())),
                  .killed = false};
    }
    const int kind = bounty.kind;
    if (kind == 0) {
        return {BountyAnswer::Gone, 0};
    }
    if (!bounty.killed) {
        return {BountyAnswer::Hunt, kind};
    }
    bounty.kind = 0;
    bounty.killed = false;
    return {BountyAnswer::Paid, kind};
}

} // namespace mm6r::rules
