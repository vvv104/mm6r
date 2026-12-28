#include "mm6r/rules/monster_acts.h"

#include <nlohmann/json.hpp>

#include <charconv>
#include <exception>
#include <format>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

// An object of words (or numbers) to whole numbers into `into`.
template <typename Key, typename Value>
bool wordsOf(const nlohmann::json& json, const char* key, std::map<Key, Value, std::less<>>& into) {
    const auto found = json.find(key);
    if (found == json.end() || !found->is_object()) {
        return false;
    }
    for (const auto& [word, value] : found->items()) {
        if (!value.is_number_integer() || value.get<long long>() < 0) {
            return false;
        }
        if constexpr (std::is_same_v<Key, std::string>) {
            into.emplace(word, static_cast<Value>(value.get<long long>()));
        } else {
            Key number{};
            const auto* end = word.data() + word.size();
            if (std::from_chars(word.data(), end, number).ptr != end) {
                return false;
            }
            into.emplace(number, static_cast<Value>(value.get<long long>()));
        }
    }
    return true;
}

Result<MissileRules> parseMissiles(const nlohmann::json& json) {
    MissileRules out;
    std::map<int, std::uint16_t, std::less<>> spellObjects;
    std::map<std::uint16_t, std::uint16_t, std::less<>> bursts;
    const auto heights = [&](const char* key, float& into) {
        const auto found = json.find(key);
        if (found == json.end() || !found->is_number()) {
            return false;
        }
        into = found->get<float>();
        return true;
    };
    const auto swaps = json.find("swaps");
    if (!json.is_object() || !wordsOf(json, "first", out.first) || !wordsOf(json, "second", out.second) ||
        !wordsOf(json, "spellWords", out.spellWords) || !wordsOf(json, "spellObjects", spellObjects) ||
        !wordsOf(json, "bursts", bursts) || !heights("attackHeight", out.attackHeight) ||
        !heights("spellHeight", out.spellHeight) || !heights("reach", out.reach) || swaps == json.end() ||
        !swaps->is_array()) {
        return makeError("first, second, spellWords, spellObjects and bursts of whole numbers, attackHeight, "
                         "spellHeight, reach and swaps are required",
                         "missiles");
    }
    out.spellObjects.insert(spellObjects.begin(), spellObjects.end());
    out.bursts.insert(bursts.begin(), bursts.end());
    if (const auto lost = json.find("lostBeyond"); lost != json.end()) {
        const auto never = json.find("neverLost");
        if (!lost->is_number() || never == json.end() || !never->is_array() ||
            !std::ranges::all_of(*never, [](const nlohmann::json& n) { return n.is_number_unsigned(); })) {
            return makeError("lostBeyond is a number, with neverLost a list of objects", "missiles");
        }
        out.lostBeyond = lost->get<float>();
        for (const auto& n : *never) {
            out.neverLost.push_back(n.get<std::uint16_t>());
        }
    }
    if (const auto pictured = json.find("pictureReach"); pictured != json.end()) {
        if (!pictured->is_array() ||
            !std::ranges::all_of(*pictured, [](const nlohmann::json& n) { return n.is_number_unsigned(); })) {
            return makeError("pictureReach is a list of objects", "missiles");
        }
        for (const auto& n : *pictured) {
            out.pictureReach.push_back(n.get<std::uint16_t>());
        }
    }
    if (const auto deflected = json.find("deflected"); deflected != json.end()) {
        const auto keep = json.find("deflectKeep");
        if (!deflected->is_array() ||
            !std::ranges::all_of(*deflected,
                                 [](const nlohmann::json& n) { return n.is_number_unsigned(); }) ||
            keep == json.end() || !keep->is_number() || keep->get<float>() <= 0.0f ||
            keep->get<float>() > 1.0f) {
            return makeError("deflected is a list of objects, with deflectKeep a share up to 1", "missiles");
        }
        for (const auto& n : *deflected) {
            out.deflected.push_back(n.get<std::uint16_t>());
        }
        out.deflectKeep = keep->get<float>();
    }
    // "shatters": {"<object>": {"into", "pieces", "turn", "turnUnits", "speed"}}.
    if (const auto shatters = json.find("shatters"); shatters != json.end()) {
        if (!shatters->is_object()) {
            return makeError("shatters is an object", "missiles");
        }
        for (const auto& [key, shatter] : shatters->items()) {
            std::uint16_t object = 0;
            const auto* end = key.data() + key.size();
            const auto number = [&shatter](const char* name) {
                const auto found = shatter.find(name);
                return found != shatter.end() && found->is_number() ? found->get<double>() : 0.0;
            };
            if (std::from_chars(key.data(), end, object).ptr != end || !shatter.is_object() ||
                number("into") <= 0.0 || number("pieces") <= 0.0 || number("turnUnits") <= 0.0 ||
                number("speed") <= 0.0) {
                return makeError(
                    "each shatter: an object's number with into, pieces, turn, turnUnits and speed",
                    "missiles");
            }
            constexpr double kTurn = 6.283185307179586;
            out.shatters.emplace(object,
                                 MissileRules::Shatter{
                                     .into = static_cast<std::uint16_t>(number("into")),
                                     .pieces = static_cast<int>(number("pieces")),
                                     .turn = static_cast<float>(number("turn") * kTurn / number("turnUnits")),
                                     .speed = static_cast<float>(number("speed"))});
        }
    }
    for (const auto& swap : *swaps) {
        const auto kinds = swap.find("kinds");
        const auto from = swap.find("from");
        const auto to = swap.find("to");
        if (!swap.is_object() || kinds == swap.end() || !kinds->is_array() || from == swap.end() ||
            !from->is_number_integer() || to == swap.end() || !to->is_number_integer()) {
            return makeError("each swap has kinds, from and to", "missiles");
        }
        MissileRules::Swap made{
            .kinds = {}, .from = from->get<std::uint16_t>(), .to = to->get<std::uint16_t>()};
        for (const auto& kind : *kinds) {
            if (!kind.is_number_integer()) {
                return makeError("each swap's kinds are whole numbers", "missiles");
            }
            made.kinds.push_back(kind.get<int>());
        }
        out.swaps.push_back(std::move(made));
    }
    return out;
}

} // namespace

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
        !number("sightIndoors", out.sightIndoors) || !number("pausePercent", out.pausePercent) ||
        !number("pause", out.pause) || !number("pauseSpread", out.pauseSpread) ||
        !number("turnSpread", out.turnSpread) || !number("walkTicks", out.walkTicks) ||
        !number("bump", out.bump) || !number("fastest", out.fastest) ||
        !number("fallGravity", out.fallGravity) || !number("shoreTurn", out.shoreTurn) ||
        !number("shoreFlee", out.shoreFlee) || !number("hostile", out.hostile) ||
        !number("meleeReach", out.meleeReach) || !number("closeReach", out.closeReach) ||
        !number("attackReach", out.attackReach) || !number("chaseNear", out.chaseNear) ||
        !number("chaseFar", out.chaseFar) || !number("chaseLong", out.chaseLong) ||
        !number("chaseTurn", out.chaseTurn) || !number("circleTurn", out.circleTurn) ||
        !number("circleTicks", out.circleTicks) || !number("blindTicks", out.blindTicks) ||
        !number("recoveryScale", out.recoveryScale) || !number("faceSpread", out.faceSpread) ||
        anger == entry->end() || !anger->is_array() || anger->size() != out.anger.size() ||
        water == entry->end() || !water->is_array() || radii == entry->end() || !radii->is_array() ||
        radii->size() != out.wanderRadius.size()) {
        return makeError(
            "stand, fidgetPercent, walkOffset, nearMost, nearOutdoors, nearIndoors, sightIndoors, five "
            "wanderRadius, pausePercent, pause, pauseSpread, turnSpread, walkTicks, bump, "
            "fastest, waterKinds, shoreTurn, shoreFlee, hostile, four anger, "
            "meleeReach, closeReach, attackReach, chaseNear, chaseFar, chaseLong, chaseTurn, "
            "circleTurn, circleTicks, blindTicks, recoveryScale and faceSpread are required",
            where);
    }
    if (entry->contains("pushKept") &&
        (!number("pushKept", out.pushKept) || out.pushKept >= 1.0f ||
         !number("pushFramesPerSecond", out.pushFramesPerSecond) || !number("pushStops", out.pushStops))) {
        return makeError("pushKept is under 1, with a pushFramesPerSecond and a pushStops", where);
    }
    if (entry->contains("shove") && (!number("shove", out.shove) || out.shove > 1.0f)) {
        return makeError("shove is a number from 0 to 1", where);
    }
    for (std::size_t i = 0; i < out.wanderRadius.size(); ++i) {
        if (!(*radii)[i].is_number()) {
            return makeError("each wanderRadius is a number", where);
        }
        out.wanderRadius[i] = (*radii)[i].get<float>();
    }
    if (const auto spells = entry->find("spells"); spells != entry->end()) {
        const auto slots = spells->find("slots");
        const auto undead = spells->find("undead");
        if (!spells->is_object() || slots == spells->end() || !slots->is_object() ||
            undead == spells->end() || !undead->is_array()) {
            return makeError("spells with slots and undead are required", where);
        }
        for (const auto& [name, slot] : slots->items()) {
            if (!slot.is_number_unsigned() || slot.get<std::size_t>() >= 9) {
                return makeError("a slot 0 to 8 is required", where + ".spells.slots");
            }
            out.spellSlots.emplace(name, slot.get<std::size_t>());
        }
        for (const auto& kind : *undead) {
            if (!kind.is_number_integer()) {
                return makeError("kinds are numbers", where + ".spells.undead");
            }
            out.undead.push_back(kind.get<int>());
        }
    }
    if (const auto flee = entry->find("flee"); flee != entry->end()) {
        try {
            for (const auto& [mind, share] : flee->at("wounded").items()) {
                out.fleeWounded.emplace(mind, share.get<float>());
            }
            out.fleeReach = flee->at("reach").get<float>();
            out.yellReach = flee->at("yell").get<float>();
            out.fleeMost = flee->at("most").get<std::int32_t>();
            out.fleeTurn = flee->at("turn").get<int>();
            out.fleeTurnSpread = flee->at("turnSpread").get<int>();
        } catch (const std::exception&) {
            return makeError("flee with wounded, reach, yell, most, turn and turnSpread is required", where);
        }
    }
    if (const auto ways = entry->find("ways"); ways != entry->end()) {
        try {
            out.ways = {.cellIndoors = ways->at("cellIndoors").get<float>(),
                        .cellOutdoors = ways->at("cellOutdoors").get<float>(),
                        .most = ways->at("most").get<std::size_t>(),
                        .atOnce = ways->at("atOnce").get<std::size_t>(),
                        .again = ways->at("again").get<std::int32_t>(),
                        .home = ways->at("home").get<float>(),
                        .drop = ways->at("drop").get<float>()};
        } catch (const std::exception&) {
            return makeError("ways with cellIndoors, cellOutdoors, most, atOnce, again, home and drop is "
                             "required",
                             where);
        }
        if (out.ways->cellIndoors <= 0.0f || out.ways->cellOutdoors <= 0.0f || out.ways->atOnce == 0) {
            return makeError("the cells and atOnce of ways are above 0", where);
        }
    }
    if (const auto seen = entry->find("witnesses"); seen != entry->end()) {
        try {
            out.witnesses = {.reach = seen->at("reach").get<float>(),
                             .family = seen->at("family").get<int>(),
                             .oneFamily = seen->at("oneFamily").get<std::vector<int>>(),
                             .hurt = seen->at("hurt").get<int>(),
                             .slain = seen->at("slain").get<int>()};
        } catch (const std::exception&) {
            return makeError("witnesses with reach, family, oneFamily, hurt and slain is required", where);
        }
        if (out.witnesses->family <= 0) {
            return makeError("the family of witnesses is above 0", where);
        }
    }
    if (const auto missiles = entry->find("missiles"); missiles != entry->end()) {
        auto read = parseMissiles(*missiles);
        if (!read) {
            return makeError(read.error().message, where + ": missiles");
        }
        out.missiles = std::move(read.value());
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
