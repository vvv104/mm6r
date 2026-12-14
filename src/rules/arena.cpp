#include "mm6r/rules/arena.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>

namespace mm6r::rules {

core::Result<ArenaRules> parseArena(std::string_view json, std::string_view source) {
    const auto where = std::format("{}: arena", source);
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (!root.is_object() || !root.contains("arena")) {
        return core::makeError("an object is required", where);
    }
    ArenaRules out;
    try {
        const auto& a = root.at("arena");
        out.map = a.at("map").get<std::string>();
        out.topic = a.at("topic").get<std::uint32_t>();
        out.welcomeText = a.at("welcomeText").get<std::size_t>();
        out.startText = a.at("startText").get<std::size_t>();
        out.notYetText = a.at("notYetText").get<std::size_t>();
        out.wonText = a.at("wonText").get<std::size_t>();
        out.doneText = a.at("doneText").get<std::size_t>();
        out.kinds = a.at("kinds").get<int>();
        out.mostKinds = a.at("mostKinds").get<std::size_t>();
        out.mostLevel = a.at("mostLevel").get<int>();
        out.party = a.at("party").get<std::array<int, 4>>();
        out.floor = a.at("floor").get<int>();
        out.places = a.at("places").get<std::vector<std::array<int, 2>>>();
        for (const auto& level : a.at("levels")) {
            out.levels.push_back({.text = level.at("text").get<std::size_t>(),
                                  .weakest = level.at("weakest").get<double>(),
                                  .strongest = level.at("strongest").get<double>(),
                                  .monsters = level.at("monsters").get<std::array<int, 2>>(),
                                  .goldPerLevel = level.at("goldPerLevel").get<int>(),
                                  .award = level.at("award").get<std::size_t>()});
        }
    } catch (const nlohmann::json::exception& e) {
        return core::makeError(std::format("does not read: {}", e.what()), where);
    }
    if (out.levels.size() != kArenaLevels) {
        return core::makeError(std::format("{} levels are required", kArenaLevels), where + ".levels");
    }
    if (std::ranges::any_of(out.levels, [&out](const ArenaRules::Level& level) {
            return level.monsters[0] < 0 || level.monsters[1] < level.monsters[0] ||
                   std::cmp_greater(level.monsters[1], out.places.size());
        })) {
        return core::makeError("more monsters than places", where + ".levels");
    }
    return out;
}

std::pair<int, int> arenaMonsterLevels(const ArenaRules& rules, const ArenaRules::Level& level,
                                       int partyLevel) {
    const auto times = [partyLevel](double factor) { return static_cast<int>(partyLevel * factor); };
    return {std::clamp(times(level.weakest), 1, rules.mostLevel),
            std::min(times(level.strongest), rules.mostLevel)};
}

std::vector<int> arenaMonsters(const ArenaRules& rules, const ArenaRules::Level& level, int partyLevel,
                               std::span<const int> levels, const Random& random) {
    const auto [weakest, strongest] = arenaMonsterLevels(rules, level, partyLevel);
    std::vector<int> fitting;
    for (int kind = 1; kind <= rules.kinds && std::cmp_less_equal(kind, levels.size()); ++kind) {
        const int its = levels[static_cast<std::size_t>(kind) - 1];
        if (its >= weakest && its <= strongest) {
            fitting.push_back(kind);
        }
    }
    if (fitting.empty()) {
        return {};
    }
    std::vector<int> picked(std::min(rules.mostKinds, fitting.size()));
    for (auto& kind : picked) {
        kind = fitting[random(fitting.size())];
    }
    const auto [least, most] = level.monsters;
    std::vector<int> out(static_cast<std::size_t>(least) +
                         random(static_cast<std::size_t>(most - least) + 1));
    for (auto& kind : out) {
        kind = picked[random(picked.size())];
    }
    return out;
}

} // namespace mm6r::rules
