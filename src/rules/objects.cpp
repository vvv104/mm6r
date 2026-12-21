#include "mm6r/rules/objects.h"

#include <nlohmann/json.hpp>

#include <cmath>
#include <format>
#include <string>
#include <tuple>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

constexpr float kOne = 65536.0f; // the exe's 16.16 fixed point

} // namespace

float ObjectRules::groundKeeps(float seconds) const {
    return std::pow(strikeKeeps(), seconds * frictionFramesPerSecond);
}

float ObjectRules::strikeKeeps() const {
    return static_cast<float>(friction) / kOne;
}

Result<ObjectRules> parseObjectRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    ObjectRules out;
    const auto entry = root.find("objects");
    if (entry == root.end()) {
        return out;
    }
    const auto where = std::format("{}: objects", source);
    if (!entry->is_object()) {
        return makeError("an object is required", where);
    }
    for (const auto& [name, field] :
         {std::tuple{"gravity", &out.gravity},
          std::tuple{"frictionFramesPerSecond", &out.frictionFramesPerSecond},
          std::tuple{"restSpeed", &out.restSpeed}, std::tuple{"leastTurn", &out.leastTurn},
          std::tuple{"leastBounce", &out.leastBounce}, std::tuple{"throwSpeed", &out.throwSpeed},
          std::tuple{"splashAbove", &out.splashAbove}}) {
        const auto value = entry->find(name);
        if (value == entry->end() || !value->is_number() || value->get<float>() < 0.0f) {
            return makeError("a number from 0 is required", std::format("{}.{}", where, name));
        }
        *field = value->get<float>();
    }
    for (const auto& [name, field, least] :
         {std::tuple{"friction", &out.friction, 0}, std::tuple{"throwPitch", &out.throwPitch, 0},
          std::tuple{"angleUnits", &out.angleUnits, 1}, std::tuple{"splash", &out.splash, 0}}) {
        const auto value = entry->find(name);
        if (value == entry->end() || !value->is_number_integer() || value->get<int>() < least) {
            return makeError(std::format("a whole number from {} is required", least),
                             std::format("{}.{}", where, name));
        }
        *field = value->get<int>();
    }
    if (out.leastTurn <= 0.0f || out.frictionFramesPerSecond <= 0.0f) {
        return makeError("leastTurn and frictionFramesPerSecond must be above 0", where);
    }
    if (const auto bits = entry->find("foundQuestBits"); bits != entry->end()) {
        if (!bits->is_array()) {
            return makeError("a list of [item, bit] is required", std::format("{}.foundQuestBits", where));
        }
        for (const auto& pair : *bits) {
            if (!pair.is_array() || pair.size() != 2 || !pair[0].is_number_integer() ||
                !pair[1].is_number_integer()) {
                return makeError("a list of [item, bit] is required",
                                 std::format("{}.foundQuestBits", where));
            }
            out.foundQuestBits.insert_or_assign(pair[0].get<std::int32_t>(), pair[1].get<std::int32_t>());
        }
    }
    if (const auto steps = entry->find("skippedSteps"); steps != entry->end()) {
        try {
            for (const auto& one : *steps) {
                out.skippedSteps.push_back({.map = one.at("map").get<std::string>(),
                                            .event = one.at("event").get<int>(),
                                            .step = one.at("step").get<int>(),
                                            .op = one.at("op").get<int>(),
                                            .variable = one.at("variable").get<int>(),
                                            .value = one.at("value").get<int>()});
            }
        } catch (const std::exception&) {
            return makeError("a list of {map, event, step, op, variable, value} is required",
                             std::format("{}.skippedSteps", where));
        }
    }
    return out;
}

} // namespace mm6r::rules
