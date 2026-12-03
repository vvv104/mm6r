#include "mm6r/rules/monster_acts.h"

#include <nlohmann/json.hpp>

#include <format>
#include <string>
#include <type_traits>

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<MonsterActRules> parseMonsterActs(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    MonsterActRules out;
    const auto entry = root.find("monsterActs");
    if (entry == root.end()) {
        return out;
    }
    const auto where = std::format("{}: monsterActs", source);
    if (!entry->is_object()) {
        return makeError("an object is required", where);
    }
    const auto number = [&](const char* key, auto& into) {
        const auto found = entry->find(key);
        if (found == entry->end() || !found->is_number() || found->get<double>() < 0.0) {
            return false;
        }
        into = found->get<std::remove_reference_t<decltype(into)>>();
        return true;
    };
    const auto radii = entry->find("wanderRadius");
    const auto water = entry->find("waterKinds");
    const auto anger = entry->find("anger");
    if (!number("stand", out.stand) || !number("fidgetPercent", out.fidgetPercent) ||
        !number("walkOffset", out.walkOffset) || !number("nearMost", out.nearMost) ||
        !number("nearOutdoors", out.nearOutdoors) || !number("nearIndoors", out.nearIndoors) ||
        !number("pausePercent", out.pausePercent) || !number("pause", out.pause) ||
        !number("pauseSpread", out.pauseSpread) || !number("turnSpread", out.turnSpread) ||
        !number("walkTicks", out.walkTicks) || !number("bump", out.bump) || !number("fastest", out.fastest) ||
        !number("shoreTurn", out.shoreTurn) || !number("shoreFlee", out.shoreFlee) ||
        !number("hostile", out.hostile) || !number("meleeReach", out.meleeReach) ||
        !number("closeReach", out.closeReach) || !number("attackReach", out.attackReach) ||
        !number("chaseNear", out.chaseNear) || !number("chaseFar", out.chaseFar) ||
        !number("chaseLong", out.chaseLong) || !number("chaseTurn", out.chaseTurn) ||
        !number("circleTurn", out.circleTurn) || !number("circleTicks", out.circleTicks) ||
        !number("blindTicks", out.blindTicks) || !number("recoveryScale", out.recoveryScale) ||
        !number("faceSpread", out.faceSpread) || anger == entry->end() || !anger->is_array() ||
        anger->size() != out.anger.size() || water == entry->end() || !water->is_array() ||
        radii == entry->end() || !radii->is_array() || radii->size() != out.wanderRadius.size()) {
        return makeError("stand, fidgetPercent, walkOffset, nearMost, nearOutdoors, nearIndoors, five "
                         "wanderRadius, pausePercent, pause, pauseSpread, turnSpread, walkTicks, bump, "
                         "fastest, waterKinds, shoreTurn, shoreFlee, hostile, four anger, "
                         "meleeReach, closeReach, attackReach, chaseNear, chaseFar, chaseLong, chaseTurn, "
                         "circleTurn, circleTicks, blindTicks, recoveryScale and faceSpread are required",
                         where);
    }
    for (std::size_t i = 0; i < out.wanderRadius.size(); ++i) {
        if (!(*radii)[i].is_number()) {
            return makeError("each wanderRadius is a number", where);
        }
        out.wanderRadius[i] = (*radii)[i].get<float>();
    }
    for (std::size_t i = 0; i < out.anger.size(); ++i) {
        if (!(*anger)[i].is_number()) {
            return makeError("each anger is a number", where);
        }
        out.anger[i] = (*anger)[i].get<float>();
    }
    for (const auto& kind : *water) {
        if (!kind.is_number_integer()) {
            return makeError("each waterKinds is a whole number", where);
        }
        out.waterKinds.push_back(kind.get<int>());
    }
    if (out.fidgetPercent > 100 || out.pausePercent > 100 || out.pauseSpread < 1 || out.turnSpread < 1 ||
        out.chaseLong < 1 || out.faceSpread < 1) {
        return makeError(
            "the percents at most 100, pauseSpread, turnSpread, chaseLong and faceSpread at least 1", where);
    }
    return out;
}

} // namespace mm6r::rules
