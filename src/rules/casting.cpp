#include "mm6r/rules/casting.h"

#include "mm6r/data/spell_table.h"
#include "mm6r/rules/item_generation.h"
#include "mm6r/rules/spells.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <charconv>
#include <format>
#include <functional>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

bool isIntegers(const nlohmann::json& value) {
    return value.is_array() &&
           std::ranges::all_of(value, [](const nlohmann::json& v) { return v.is_number_integer(); });
}

bool isIndices(const nlohmann::json& value) {
    return value.is_array() &&
           std::ranges::all_of(value, [](const nlohmann::json& v) { return v.is_number_unsigned(); });
}

// The school of `spell`; nullopt for no spell of a school.
std::optional<std::size_t> schoolOf(const GuildRules& guilds, int spell) noexcept {
    if (spell < 1 || guilds.spellsPerSchool <= 0) {
        return std::nullopt;
    }
    const auto school = static_cast<std::size_t>((spell - 1) / guilds.spellsPerSchool);
    return school < guilds.schools.size() ? std::optional(school) : std::nullopt;
}

// The item worn in `slot` that is not broken; null if none.
const CharacterItem* whole(const Character& character, std::size_t slot) noexcept {
    const auto at = slot < character.equipment.size() ? character.equipment.at(slot) : 0;
    if (at <= 0 || static_cast<std::size_t>(at) > character.items.size()) {
        return nullptr;
    }
    const auto& item = character.items.at(static_cast<std::size_t>(at) - 1);
    return (item.flags & kBroken) != 0 ? nullptr : &item;
}

// The parts of the `casting` object that may be absent; an error for what is
// wrong in one.
std::optional<core::Error> readOptionalParts(const nlohmann::json& c, std::string_view source,
                                             CastingRules& out) {
    const auto bad = [&](std::string_view what) {
        return makeError("missing or wrong", std::format("{}: casting.{}", source, what));
    };
    const auto numberOf = [](const std::string& key) -> std::optional<int> {
        int spell = 0;
        const auto parsed = std::from_chars(key.data(), key.data() + key.size(), spell);
        if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size()) {
            return std::nullopt;
        }
        return spell;
    };
    const auto three = [](const nlohmann::json& value, std::array<int, 3>& into) {
        if (!value.is_array() || value.size() != 3 ||
            !std::ranges::all_of(value, [](const nlohmann::json& one) { return one.is_number_integer(); })) {
            return false;
        }
        for (std::size_t m = 0; m < 3; ++m) {
            into.at(m) = value[m].get<int>();
        }
        return true;
    };
    if (const auto hexes = c.find("hexes"); hexes != c.end()) {
        if (!hexes->is_object()) {
            return bad("hexes");
        }
        for (const auto& [key, value] : hexes->items()) {
            const auto spell = numberOf(key);
            CastingRules::Hex hex;
            const auto name = value.find("spell");
            const auto seconds = value.find("seconds");
            if (!spell || !value.is_object() || name == value.end() || !name->is_string() ||
                seconds == value.end() || !three(*seconds, hex.seconds)) {
                return bad("hexes");
            }
            hex.spell = name->get<std::string>();
            hex.plus = value.value("plus", 0);
            if (const auto power = value.find("power"); power != value.end() && !three(*power, hex.power)) {
                return bad("hexes");
            }
            hex.mass = value.value("mass", false);
            hex.resisted = value.value("resisted", true);
            hex.undead = value.value("undead", 0);
            out.hexes[*spell] = hex;
        }
    }
    if (const auto darknesses = c.find("darknesses"); darknesses != c.end()) {
        if (!darknesses->is_object()) {
            return bad("darknesses");
        }
        for (const auto& [key, value] : darknesses->items()) {
            const auto spell = numberOf(key);
            if (!spell || !value.is_object()) {
                return bad("darknesses");
            }
            try {
                CastingRules::Darkness dark{.in = value.at("in").get<float>(),
                                            .hold = value.at("hold").get<float>(),
                                            .out = value.at("out").get<float>(),
                                            .curses = value.at("curses").get<std::vector<std::string>>(),
                                            .ticks = value.at("ticks").get<int>(),
                                            .most = value.at("most").get<int>(),
                                            .power = value.at("power").get<std::array<int, 2>>(),
                                            .sound = value.value("sound", std::string{}),
                                            .stunAs = value.value("stunAs", 0)};
                if (dark.in <= 0.0f || dark.out <= 0.0f || dark.most < 1 || dark.power[0] > dark.power[1]) {
                    return bad("darknesses");
                }
                out.darknesses[*spell] = std::move(dark);
            } catch (const nlohmann::json::exception&) {
                return bad("darknesses");
            }
        }
    }
    out.massSight = c.value("massSight", 0.0f);
    out.perDayText = c.value("perDayText", 0);
    if (const auto perDay = c.find("perDay"); perDay != c.end()) {
        if (!perDay->is_object()) {
            return bad("perDay");
        }
        for (const auto& [key, value] : perDay->items()) {
            const auto spell = numberOf(key);
            if (!spell || !three(value, out.perDay[*spell])) {
                return bad("perDay");
            }
        }
    }
    if (const auto foods = c.find("foods"); foods != c.end()) {
        if (!foods->is_object()) {
            return bad("foods");
        }
        for (const auto& [key, value] : foods->items()) {
            const auto spell = numberOf(key);
            CastingRules::Food food;
            const auto perTen = value.find("perTen");
            if (!spell || !value.is_object() || perTen == value.end() || !three(*perTen, food.perTen) ||
                !value.contains("text")) {
                return bad("foods");
            }
            food.text = value["text"].get<int>();
            out.foods[*spell] = food;
        }
    }
    if (const auto interventions = c.find("interventions"); interventions != c.end()) {
        if (!interventions->is_object()) {
            return bad("interventions");
        }
        for (const auto& [key, value] : interventions->items()) {
            const auto spell = numberOf(key);
            if (!spell || !value.is_object() || !value.contains("years") || !value.contains("most")) {
                return bad("interventions");
            }
            out.interventions[*spell] = {.years = value["years"].get<int>(),
                                         .most = value["most"].get<int>()};
        }
    }
    if (const auto picks = c.find("itemPicks"); picks != c.end()) {
        if (!picks->is_array() ||
            !std::ranges::all_of(*picks, [](const nlohmann::json& one) { return one.is_number_integer(); })) {
            return bad("itemPicks");
        }
        for (const auto& one : *picks) {
            out.itemPicks.insert(one.get<int>());
        }
    }
    if (const auto gildings = c.find("gildings"); gildings != c.end()) {
        if (!gildings->is_object()) {
            return bad("gildings");
        }
        for (const auto& [key, value] : gildings->items()) {
            const auto spell = numberOf(key);
            CastingRules::Gilding one;
            const auto percent = value.find("percent");
            if (!spell || !value.is_object() || percent == value.end() || !three(*percent, one.percent) ||
                !value.contains("chance") || !value.contains("below") || !value.contains("text")) {
                return bad("gildings");
            }
            one.chance = value["chance"].get<int>();
            one.below = value["below"].get<int>();
            one.text = value["text"].get<int>();
            out.gildings[*spell] = one;
        }
    }
    if (const auto portal = c.find("townPortal"); portal != c.end()) {
        const auto towns = portal->is_object() ? portal->find("towns") : portal->end();
        if (!portal->is_object() || towns == portal->end() || !towns->is_array() ||
            !std::ranges::all_of(std::array{"spell", "chance", "defaultTown", "titleText", "hintText"},
                                 [&](const char* key) {
                                     return portal->contains(key) && (*portal)[key].is_number_integer();
                                 })) {
            return bad("townPortal");
        }
        CastingRules::TownPortal one{.spell = (*portal)["spell"].get<int>(),
                                     .chance = (*portal)["chance"].get<int>(),
                                     .defaultTown = (*portal)["defaultTown"].get<int>(),
                                     .titleText = (*portal)["titleText"].get<int>(),
                                     .hintText = (*portal)["hintText"].get<int>(),
                                     .towns = {}};
        for (const auto& town : *towns) {
            const auto at = town.is_object() ? town.find("at") : town.end();
            if (!town.is_object() || at == town.end() || !at->is_array() || at->size() != 3 ||
                !std::ranges::all_of(*at, [](const nlohmann::json& v) { return v.is_number_integer(); }) ||
                !town.contains("map") || !town["map"].is_string() ||
                !std::ranges::all_of(std::array{"mapStats", "yaw", "nameText"}, [&](const char* key) {
                    return town.contains(key) && town[key].is_number_integer();
                })) {
                return bad("townPortal.towns");
            }
            one.towns.push_back({.mapStats = town["mapStats"].get<int>(),
                                 .map = town["map"].get<std::string>(),
                                 .at = {(*at)[0].get<int>(), (*at)[1].get<int>(), (*at)[2].get<int>()},
                                 .yaw = town["yaw"].get<int>(),
                                 .nameText = town["nameText"].get<int>()});
        }
        out.townPortal = std::move(one);
    }
    if (const auto enchanting = c.find("enchanting"); enchanting != c.end()) {
        const auto& e = *enchanting;
        const auto ofThree = [&](const char* key) {
            const auto found = e.find(key);
            return found != e.end() && found->is_array() && found->size() == 3 &&
                   std::ranges::all_of(*found, [](const nlohmann::json& v) { return v.is_number_integer(); });
        };
        if (!e.is_object() || !ofThree("levels") || !ofThree("specialPercent") ||
            !e.contains("specialLevels") || !e["specialLevels"].is_string() ||
            !std::ranges::all_of(
                std::array{"spell", "chance", "most", "least", "leastWeapon", "cheapText", "weaponMastery"},
                [&](const char* key) { return e.contains(key) && e[key].is_number_integer(); })) {
            return bad("enchanting");
        }
        out.enchanting = CastingRules::Enchanting{
            .spell = e["spell"].get<int>(),
            .chance = e["chance"].get<int>(),
            .most = e["most"].get<std::int32_t>(),
            .least = e["least"].get<int>(),
            .leastWeapon = e["leastWeapon"].get<int>(),
            .cheapText = e["cheapText"].get<int>(),
            .weaponMastery = e["weaponMastery"].get<int>(),
            .levels = {e["levels"][0].get<int>(), e["levels"][1].get<int>(), e["levels"][2].get<int>()},
            .specialPercent = {e["specialPercent"][0].get<int>(), e["specialPercent"][1].get<int>(),
                               e["specialPercent"][2].get<int>()},
            .specialLevels = e["specialLevels"].get<std::string>()};
    }
    if (const auto beacon = c.find("lloydsBeacon"); beacon != c.end()) {
        const auto ints = [&](const char* key, std::size_t size) {
            const auto found = beacon->find(key);
            return found != beacon->end() && found->is_array() && found->size() == size &&
                   std::ranges::all_of(*found, [](const nlohmann::json& v) { return v.is_number_integer(); });
        };
        const auto maps = beacon->is_object() ? beacon->find("refusedMaps") : beacon->end();
        if (!beacon->is_object() || !ints("slots", 3) || !ints("seconds", 3) || !ints("hourTexts", 2) ||
            !ints("dayTexts", 2) || maps == beacon->end() || !maps->is_array() ||
            !std::ranges::all_of(*maps, [](const nlohmann::json& v) { return v.is_string(); }) ||
            !std::ranges::all_of(std::array{"spell", "setText", "recallText", "availableText", "recallHint",
                                            "setOverHint", "setToHint"},
                                 [&](const char* key) {
                                     return beacon->contains(key) && (*beacon)[key].is_number_integer();
                                 })) {
            return bad("lloydsBeacon");
        }
        const auto& b = *beacon;
        CastingRules::LloydsBeacon one{
            .spell = b["spell"].get<int>(),
            .slots = {b["slots"][0].get<int>(), b["slots"][1].get<int>(), b["slots"][2].get<int>()},
            .seconds = {b["seconds"][0].get<std::int64_t>(), b["seconds"][1].get<std::int64_t>(),
                        b["seconds"][2].get<std::int64_t>()},
            .refusedMaps = maps->get<std::vector<std::string>>(),
            .setText = b["setText"].get<int>(),
            .recallText = b["recallText"].get<int>(),
            .availableText = b["availableText"].get<int>(),
            .recallHint = b["recallHint"].get<int>(),
            .setOverHint = b["setOverHint"].get<int>(),
            .setToHint = b["setToHint"].get<int>(),
            .hourTexts = {b["hourTexts"][0].get<int>(), b["hourTexts"][1].get<int>()},
            .dayTexts = {b["dayTexts"][0].get<int>(), b["dayTexts"][1].get<int>()}};
        out.lloydsBeacon = std::move(one);
    }
    if (const auto party = c.find("burstPartyRadius"); party != c.end()) {
        if (!party->is_number()) {
            return bad("burstPartyRadius");
        }
        out.burstPartyRadius = party->get<float>();
    }
    if (const auto kinds = c.find("harmKinds"); kinds != c.end()) {
        if (!kinds->is_object() || !std::ranges::all_of(kinds->items(), [](const auto& one) {
                return one.value().is_number_integer();
            })) {
            return bad("harmKinds");
        }
        for (const auto& [key, value] : kinds->items()) {
            out.harmKinds[key] = value.get<int>();
        }
    }
    if (const auto picks = c.find("targetPicks"); picks != c.end()) {
        if (!picks->is_array() ||
            !std::ranges::all_of(*picks, [](const nlohmann::json& one) { return one.is_number_integer(); })) {
            return bad("targetPicks");
        }
        for (const auto& one : *picks) {
            out.targetPicks.insert(one.get<int>());
        }
    }
    if (const auto far = c.find("farClicks"); far != c.end()) {
        if (!far->is_array() ||
            !std::ranges::all_of(*far, [](const nlohmann::json& one) { return one.is_number_integer(); })) {
            return bad("farClicks");
        }
        for (const auto& one : *far) {
            out.farClicks.insert(one.get<int>());
        }
    }
    if (const auto reach = c.find("farReach"); reach != c.end()) {
        if (!reach->is_object() || !reach->contains("hand") || !reach->contains("perStrength") ||
            !reach->contains("anywhereFrom") || !reach->at("hand").is_number() ||
            !reach->at("perStrength").is_number() || !reach->at("anywhereFrom").is_number_integer()) {
            return bad("farReach");
        }
        out.farReach = CastingRules::FarReach{.hand = reach->at("hand").get<float>(),
                                              .perStrength = reach->at("perStrength").get<float>(),
                                              .anywhereFrom = reach->at("anywhereFrom").get<int>()};
    }
    if (const auto drains = c.find("drains"); drains != c.end()) {
        if (!drains->is_array() || !std::ranges::all_of(*drains, [](const nlohmann::json& one) {
                return one.is_number_integer();
            })) {
            return bad("drains");
        }
        for (const auto& one : *drains) {
            out.drains.insert(one.get<int>());
        }
    }
    if (const auto quakes = c.find("quakes"); quakes != c.end()) {
        if (!quakes->is_object()) {
            return bad("quakes");
        }
        for (const auto& [key, value] : quakes->items()) {
            const auto spell = numberOf(key);
            if (!spell || !value.is_object() || !value.contains("ticks") || !value.contains("shake")) {
                return bad("quakes");
            }
            CastingRules::Quake quake{.ticks = value["ticks"].get<int>(), .shake = value["shake"].get<int>()};
            if (const auto rocks = value.find("rocks"); rocks != value.end()) {
                if (!rocks->is_object()) {
                    return bad("quakes");
                }
                quake.rocks = {.object = rocks->value("object", std::uint16_t{0}),
                               .count = rocks->value("count", 0),
                               .spread = rocks->value("spread", 0),
                               .above = rocks->value("above", 0.0f),
                               .speed = rocks->value("speed", 0),
                               .speedRoll = rocks->value("speedRoll", 0)};
            }
            out.quakes[*spell] = quake;
        }
    }
    if (const auto casts = c.find("itemCasts"); casts != c.end()) {
        try {
            auto& items = out.itemCasts;
            items.wandLevel = casts->at("wand").at("level").get<int>();
            items.wandMastery = casts->at("wand").at("mastery").get<int>();
            items.scrollLevel = casts->at("scroll").at("level").get<int>();
            items.scrollMastery = casts->at("scroll").at("mastery").get<int>();
            for (const auto& [item, spell] : casts->at("spells").items()) {
                items.spells.emplace(std::stoi(item), spell.get<int>());
            }
        } catch (const std::exception&) {
            return bad("itemCasts");
        }
        for (const int mastery : {out.itemCasts.wandMastery, out.itemCasts.scrollMastery}) {
            if (mastery < 1 || mastery > 3) {
                return bad("itemCasts");
            }
        }
    }
    if (const auto scripts = c.find("scripts"); scripts != c.end()) {
        try {
            for (const auto& [from, to] : scripts->at("swaps").items()) {
                out.scripts.swaps.emplace(std::stoi(from), to.get<int>());
            }
            out.scripts.flying = scripts->at("flying").get<std::set<int>>();
            out.scripts.laid = scripts->at("laid").get<std::set<int>>();
            out.scripts.curseReach = scripts->at("curseReach").get<float>();
        } catch (const std::exception&) {
            return bad("scripts");
        }
    }
    if (const auto dispels = c.find("dispels"); dispels != c.end()) {
        if (!dispels->is_array() || !std::ranges::all_of(*dispels, [](const nlohmann::json& one) {
                return one.is_number_integer();
            })) {
            return bad("dispels");
        }
        for (const auto& one : *dispels) {
            out.dispels.insert(one.get<int>());
        }
    }
    if (const auto raise = c.find("reanimates"); raise != c.end()) {
        if (!raise->is_object()) {
            return bad("reanimates");
        }
        for (const auto& [key, value] : raise->items()) {
            const auto spell = numberOf(key);
            CastingRules::Reanimate one;
            const auto perLevel = value.find("perLevel");
            if (!spell || !value.is_object() || perLevel == value.end() || !three(*perLevel, one.perLevel) ||
                !value.contains("noneText")) {
                return bad("reanimates");
            }
            one.noneText = value["noneText"].get<int>();
            out.reanimates[*spell] = one;
        }
    }
    if (const auto slays = c.find("slays"); slays != c.end()) {
        if (!slays->is_object()) {
            return bad("slays");
        }
        for (const auto& [key, value] : slays->items()) {
            const auto spell = numberOf(key);
            std::array<int, 3> percent{};
            if (!spell || !three(value, percent)) {
                return bad("slays");
            }
            out.slays[*spell] = percent;
        }
    }
    if (const auto stuns = c.find("stuns"); stuns != c.end()) {
        if (!stuns->is_object()) {
            return bad("stuns");
        }
        for (const auto& [key, value] : stuns->items()) {
            const auto spell = numberOf(key);
            CastingRules::Stun stun;
            const auto perLevel = value.find("perLevel");
            if (!spell || !value.is_object() || perLevel == value.end() || !three(*perLevel, stun.perLevel)) {
                return bad("stuns");
            }
            stun.plus = value.value("plus", 0);
            stun.push = value.value("push", 0.0f);
            out.stuns[*spell] = stun;
        }
    }
    if (const auto jumps = c.find("jumps"); jumps != c.end()) {
        if (!jumps->is_object()) {
            return bad("jumps");
        }
        for (const auto& [key, speed] : jumps->items()) {
            int spell = 0;
            const auto parsed = std::from_chars(key.data(), key.data() + key.size(), spell);
            if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() || !speed.is_number() ||
                speed.get<double>() <= 0.0) {
                return bad("jumps");
            }
            out.jumps[spell] = speed.get<float>();
        }
    }
    if (const auto sparks = c.find("sparks"); sparks != c.end()) {
        if (!sparks->is_object()) {
            return bad("sparks");
        }
        for (const auto& [key, group] : sparks->items()) {
            int spell = 0;
            const auto parsed = std::from_chars(key.data(), key.data() + key.size(), spell);
            if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() || !group.is_string()) {
                return bad("sparks");
            }
            out.sparks[spell] = group.get<std::string>();
        }
    }
    return std::nullopt;
}

} // namespace

Result<CastingRules> parseCasting(std::string_view json, std::string_view source,
                                  const CharacterRules& characters) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto entry = root.find("casting");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", std::format("{}: casting", source));
    }
    const auto& c = *entry;
    const auto bad = [&](std::string_view what) {
        return makeError("missing or wrong", std::format("{}: casting.{}", source, what));
    };
    CastingRules out;

    const auto specials = c.find("schoolSpecials");
    if (specials == c.end() || !isIntegers(*specials)) {
        return bad("schoolSpecials");
    }
    out.schoolSpecials = specials->get<std::vector<std::int32_t>>();

    const auto artifacts = c.find("artifacts");
    if (artifacts == c.end() || !artifacts->is_array()) {
        return bad("artifacts");
    }
    for (const auto& a : *artifacts) {
        if (!a.is_object() || !a.contains("item") || !a["item"].is_number_integer() || !a.contains("slots") ||
            !isIndices(a["slots"]) || !a.contains("schools") || !isIndices(a["schools"])) {
            return bad("artifacts");
        }
        out.artifacts.push_back({.item = a["item"].get<std::int32_t>(),
                                 .slots = a["slots"].get<std::vector<std::size_t>>(),
                                 .schools = a["schools"].get<std::vector<std::size_t>>()});
    }

    const auto hirelings = c.find("hirelings");
    if (hirelings == c.end() || !hirelings->is_object()) {
        return bad("hirelings");
    }
    for (const auto& [key, value] : hirelings->items()) {
        if (!value.is_number_integer() || key.empty() ||
            !std::ranges::all_of(key, [](char ch) { return ch >= '0' && ch <= '9'; })) {
            return bad("hirelings");
        }
        out.hirelings[static_cast<std::uint32_t>(std::stoul(key))] = value.get<int>();
    }

    const auto free = c.find("freeAt");
    if (free == c.end() || !free->is_array() || !std::ranges::all_of(*free, [](const nlohmann::json& pair) {
            return pair.is_array() && pair.size() == 2 && pair[0].is_number_unsigned() &&
                   pair[1].is_number_integer();
        })) {
        return bad("freeAt");
    }
    for (const auto& pair : *free) {
        out.freeAt.emplace_back(pair[0].get<std::size_t>(), pair[1].get<int>());
    }

    const auto condition = c.find("failCondition");
    if (condition == c.end() || !condition->is_string()) {
        return bad("failCondition");
    }
    const auto found =
        std::ranges::find(characters.conditions, condition->get<std::string>(), &ConditionDef::key);
    if (found == characters.conditions.end()) {
        return bad("failCondition");
    }
    out.failCondition = static_cast<int>(found - characters.conditions.begin());
    for (const auto& [key, into] :
         {std::pair{"failPercent", &out.failPercent}, std::pair{"failRecovery", &out.failRecovery}}) {
        const auto value = c.find(key);
        if (value == c.end() || !value->is_number_integer()) {
            return bad(key);
        }
        *into = value->get<int>();
    }

    const auto recovery = c.find("recovery");
    if (recovery == c.end() || !recovery->is_array() ||
        !std::ranges::all_of(*recovery,
                             [](const nlohmann::json& row) { return isIntegers(row) && row.size() == 3; })) {
        return bad("recovery");
    }
    for (const auto& row : *recovery) {
        out.recovery.push_back({row[0].get<int>(), row[1].get<int>(), row[2].get<int>()});
    }

    const auto less = c.find("recoveryLess");
    if (less == c.end() || !less->is_object()) {
        return bad("recoveryLess");
    }
    for (const auto& [key, value] : less->items()) {
        if (!value.is_number_integer() || key.empty() ||
            !std::ranges::all_of(key, [](char ch) { return ch >= '0' && ch <= '9'; })) {
            return bad("recoveryLess");
        }
        out.recoveryLess[std::stoi(key)] = value.get<int>();
    }

    const auto sooner = c.find("recoverySooner");
    if (sooner == c.end() || !sooner->is_object()) {
        return bad("recoverySooner");
    }
    for (const auto& [key, value] : sooner->items()) {
        if (!value.is_number_integer() || key.empty() ||
            !std::ranges::all_of(key, [](char ch) { return ch >= '0' && ch <= '9'; })) {
            return bad("recoverySooner");
        }
        out.recoverySooner[std::stoi(key)] = value.get<int>();
    }

    const auto damaging = c.find("damaging");
    if (damaging == c.end() || !isIntegers(*damaging)) {
        return bad("damaging");
    }
    for (const auto& spell : *damaging) {
        out.damaging.insert(spell.get<int>());
    }
    const auto clickCasts = c.find("clickCasts");
    if (clickCasts == c.end() || !isIntegers(*clickCasts)) {
        return bad("clickCasts");
    }
    for (const auto& spell : *clickCasts) {
        out.clickCasts.insert(spell.get<int>());
    }

    const auto integer = [&](const char* key, int& into) {
        const auto value = c.find(key);
        if (value == c.end() || !value->is_number_integer()) {
            return false;
        }
        into = value->get<int>();
        return true;
    };
    const auto spells = [&](const char* key, std::set<int>& into) {
        const auto value = c.find(key);
        if (value == c.end() || !isIntegers(*value)) {
            return false;
        }
        for (const auto& spell : *value) {
            into.insert(spell.get<int>());
        }
        return true;
    };
    for (const auto& [key, into] :
         {std::pair{"objectBase", &out.objectBase}, std::pair{"objectSchool", &out.objectSchool},
          std::pair{"objectStep", &out.objectStep}, std::pair{"hitLevelBonus", &out.hitLevelBonus},
          std::pair{"soundBase", &out.soundBase}, std::pair{"soundSchool", &out.soundSchool},
          std::pair{"soundStep", &out.soundStep}}) {
        if (!integer(key, *into)) {
            return bad(key);
        }
    }
    for (const auto& [key, into] :
         {std::pair{"unresisted", &out.unresisted}, std::pair{"undeadOnly", &out.undeadOnly},
          std::pair{"hitRolled", &out.hitRolled}, std::pair{"missiles", &out.missiles},
          std::pair{"halfHeight", &out.halfHeight}}) {
        if (!spells(key, *into)) {
            return bad(key);
        }
    }
    for (const auto& [key, into] :
         {std::pair{"showerRiseRoll", &out.showerRiseRoll}, std::pair{"showerSpread", &out.showerSpread}}) {
        if (!integer(key, *into)) {
            return bad(key);
        }
    }
    if (!spells("areaBursts", out.areaBursts)) {
        return bad("areaBursts");
    }
    for (const auto& [key, into] :
         {std::pair{"missileHeight", &out.missileHeight}, std::pair{"highHeight", &out.highHeight},
          std::pair{"showerAhead", &out.showerAhead}, std::pair{"showerRise", &out.showerRise},
          std::pair{"burstRadius", &out.burstRadius}, std::pair{"burstSight", &out.burstSight}}) {
        const auto value = c.find(key);
        if (value == c.end() || !value->is_number()) {
            return bad(key);
        }
        *into = value->get<float>();
    }

    const auto arc = c.find("fanArc");
    const auto fans = c.find("fans");
    if (arc == c.end() || !arc->is_number()) {
        return bad("fanArc");
    }
    out.fanArc = arc->get<float>();
    if (fans == c.end() || !fans->is_object()) {
        return bad("fans");
    }
    for (const auto& [key, fan] : fans->items()) {
        const auto counts = fan.find("counts");
        const auto pitch = fan.find("targetPitch");
        int spell = 0;
        const auto parsed = std::from_chars(key.data(), key.data() + key.size(), spell);
        if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() || !fan.is_object() ||
            counts == fan.end() || !counts->is_array() || counts->size() != 3 || pitch == fan.end() ||
            !pitch->is_boolean()) {
            return bad("fans");
        }
        CastingRules::Fan fanEntry{.counts = {}, .targetPitch = pitch->get<bool>()};
        for (std::size_t m = 0; m < 3; ++m) {
            if (!(*counts)[m].is_number_integer()) {
                return bad("fans");
            }
            fanEntry.counts.at(m) = (*counts)[m].get<int>();
        }
        out.fans[spell] = fanEntry;
    }

    const auto masteries = [](const nlohmann::json& value, std::array<int, 3>& into) {
        if (!value.is_array() || value.size() != 3) {
            return false;
        }
        for (std::size_t m = 0; m < 3; ++m) {
            if (!value[m].is_number_integer()) {
                return false;
            }
            into.at(m) = value[m].get<int>();
        }
        return true;
    };
    const auto spellKey = [](const std::string& key, int& spell) {
        const auto parsed = std::from_chars(key.data(), key.data() + key.size(), spell);
        return parsed.ec == std::errc{} && parsed.ptr == key.data() + key.size();
    };
    const auto conditionNamed = [&characters](const nlohmann::json& name) -> std::optional<std::size_t> {
        if (!name.is_string()) {
            return std::nullopt;
        }
        const auto found =
            std::ranges::find(characters.conditions, name.get<std::string>(), &ConditionDef::key);
        if (found == characters.conditions.end()) {
            return std::nullopt;
        }
        return static_cast<std::size_t>(found - characters.conditions.begin());
    };
    const auto heals = c.find("heals");
    if (heals == c.end() || !heals->is_object()) {
        return bad("heals");
    }
    for (const auto& [key, heal] : heals->items()) {
        int spell = 0;
        CastingRules::Heal healEntry;
        if (!spellKey(key, spell) || !heal.is_object() || !heal.contains("bonus") ||
            !masteries(heal.at("bonus"), healEntry.bonus)) {
            return bad("heals");
        }
        healEntry.perLevel = heal.value("perLevel", 0);
        if (const auto dice = heal.find("dice"); dice != heal.end()) {
            if (!dice->is_array() || dice->size() != 2 || !(*dice)[0].is_number_integer() ||
                !(*dice)[1].is_number_integer()) {
                return bad("heals");
            }
            healEntry.dice = (*dice)[0].get<int>();
            healEntry.sides = (*dice)[1].get<int>();
        }
        healEntry.party = heal.value("party", false);
        out.heals[spell] = healEntry;
    }
    const auto cures = c.find("cures");
    if (cures == c.end() || !cures->is_object()) {
        return bad("cures");
    }
    for (const auto& [key, cure] : cures->items()) {
        int spell = 0;
        CastingRules::Cure cureEntry;
        if (!spellKey(key, spell) || !cure.is_object() || !cure.contains("window") ||
            !masteries(cure.at("window"), cureEntry.window) || !cure.contains("conditions") ||
            !cure.at("conditions").is_array()) {
            return bad("cures");
        }
        for (const auto& name : cure.at("conditions")) {
            const auto index = conditionNamed(name);
            if (!index) {
                return bad("cures");
            }
            cureEntry.conditions.push_back(*index);
        }
        cureEntry.party = cure.value("party", false);
        cureEntry.weakens = cure.value("weakens", false);
        cureEntry.raisesTo = cure.value("raisesTo", 0);
        out.cures[spell] = cureEntry;
    }
    const auto weak = c.find("weakCondition");
    const auto weakIndex = weak != c.end() ? conditionNamed(*weak) : std::nullopt;
    if (!weakIndex) {
        return bad("weakCondition");
    }
    out.weak = *weakIndex;
    const auto unhealed = c.find("unhealed");
    if (unhealed == c.end() || !unhealed->is_array()) {
        return bad("unhealed");
    }
    for (const auto& name : *unhealed) {
        const auto index = conditionNamed(name);
        if (!index) {
            return bad("unhealed");
        }
        out.unhealed.push_back(*index);
    }
    const auto comesTo = c.find("comesTo");
    const auto comesToIndex = comesTo != c.end() ? conditionNamed(*comesTo) : std::nullopt;
    if (!comesToIndex) {
        return bad("comesTo");
    }
    out.comesTo = *comesToIndex;
    const auto shared = c.find("shared");
    if (shared == c.end() || !shared->is_object()) {
        return bad("shared");
    }
    for (const auto& [key, perLevel] : shared->items()) {
        int spell = 0;
        std::array<int, 3> many{};
        if (!spellKey(key, spell) || !masteries(perLevel, many)) {
            return bad("shared");
        }
        out.shared[spell] = many;
    }
    if (!spells("picked", out.picked)) {
        return bad("picked");
    }
    const auto enchantments = c.find("enchantments");
    if (enchantments == c.end() || !enchantments->is_object()) {
        return bad("enchantments");
    }
    for (const auto& [key, item] : enchantments->items()) {
        int spell = 0;
        CastingRules::Enchantment e;
        if (!spellKey(key, spell) || !item.is_object()) {
            return bad("enchantments");
        }
        e.party = item.value("party", false);
        const auto slots = item.find("slots");
        if (slots == item.end() || !slots->is_array() || slots->empty()) {
            return bad("enchantments");
        }
        for (const auto& name : *slots) {
            const auto slot =
                name.is_string() ? characters.buffs.slot(name.get<std::string>(), e.party) : std::nullopt;
            if (!slot || *slot >= kBuffs) {
                return bad("enchantments");
            }
            e.slots.push_back(*slot);
        }
        for (const auto& [field, into] :
             {std::pair{"power", &e.power}, std::pair{"powerPerLevel", &e.powerPerLevel},
              std::pair{"duration", &e.duration}, std::pair{"durationPerLevel", &e.durationPerLevel}}) {
            if (const auto value = item.find(field); value != item.end() && !masteries(*value, *into)) {
                return bad("enchantments");
            }
        }
        e.allFrom = item.value("allFrom", 1);
        e.notWeak = item.value("notWeak", false);
        out.enchantments[spell] = e;
    }
    const auto radii = c.find("burstRadii");
    if (radii == c.end() || !radii->is_object()) {
        return bad("burstRadii");
    }
    for (const auto& [key, item] : radii->items()) {
        int spell = 0;
        if (!spellKey(key, spell) || !out.areaBursts.contains(spell) ||
            !masteries(item, out.burstRadii[spell])) {
            return bad("burstRadii");
        }
    }
    const auto together = c.find("together");
    if (together == c.end() || !together->is_object()) {
        return bad("together");
    }
    for (const auto& [key, item] : together->items()) {
        int spell = 0;
        CastingRules::Together t;
        if (!spellKey(key, spell) || !item.is_object() || !item.contains("times") ||
            !masteries(item.at("times"), t.times) || !item.contains("spells") ||
            !item.at("spells").is_array()) {
            return bad("together");
        }
        for (const auto& each : item.at("spells")) {
            if (!each.is_number_integer() || !out.enchantments.contains(each.get<int>())) {
                return bad("together");
            }
            t.spells.push_back(each.get<int>());
        }
        out.together[spell] = t;
    }
    for (const auto& [key, into] :
         {std::pair{"pickText", &out.pickText}, std::pair{"pickRecovery", &out.pickRecovery}}) {
        if (!integer(key, *into)) {
            return bad(key);
        }
    }

    const auto showers = c.find("showers");
    if (showers == c.end() || !showers->is_object()) {
        return bad("showers");
    }
    for (const auto& [key, counts] : showers->items()) {
        int spell = 0;
        const auto parsed = std::from_chars(key.data(), key.data() + key.size(), spell);
        if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() || !counts.is_array() ||
            counts.size() != 3) {
            return bad("showers");
        }
        std::array<int, 3> many{};
        for (std::size_t m = 0; m < 3; ++m) {
            if (!counts[m].is_number_integer()) {
                return bad("showers");
            }
            many.at(m) = counts[m].get<int>();
        }
        out.showers[spell] = many;
    }
    const auto lobs = c.find("lobs");
    if (lobs == c.end() || !lobs->is_object()) {
        return bad("lobs");
    }
    for (const auto& [key, pitch] : lobs->items()) {
        int spell = 0;
        const auto parsed = std::from_chars(key.data(), key.data() + key.size(), spell);
        if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() || !pitch.is_number()) {
            return bad("lobs");
        }
        out.lobs[spell] = pitch.get<float>();
    }

    const auto areas = c.find("areas");
    if (areas == c.end() || !areas->is_object()) {
        return bad("areas");
    }
    for (const auto& [key, area] : areas->items()) {
        int spell = 0;
        const auto parsed = std::from_chars(key.data(), key.data() + key.size(), spell);
        if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() || !area.is_object()) {
            return bad("areas");
        }
        CastingRules::Area areaEntry;
        if (const auto radius = area.find("radius"); radius != area.end()) {
            if (!radius->is_array() || radius->size() != 3) {
                return bad("areas");
            }
            for (std::size_t m = 0; m < 3; ++m) {
                if (!(*radius)[m].is_number_integer()) {
                    return bad("areas");
                }
                areaEntry.radius.at(m) = (*radius)[m].get<int>();
            }
        } else if (const auto seen = area.find("seen"); seen != area.end() && seen->is_number_integer()) {
            areaEntry.seen = seen->get<int>();
        } else {
            return bad("areas");
        }
        out.areas[spell] = areaEntry;
    }
    if (const auto hours = c.find("hours"); hours != c.end()) {
        if (!hours->is_object()) {
            return bad("hours");
        }
        for (const auto& [key, given] : hours->items()) {
            int spell = 0;
            const auto parsed = std::from_chars(key.data(), key.data() + key.size(), spell);
            if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size()) {
                return bad("hours");
            }
            // One span, or a list of them.
            const auto spans = given.is_array() ? given : nlohmann::json::array({given});
            for (const auto& span : spans) {
                const auto whole = [&](const char* name) {
                    const auto value = span.find(name);
                    return value != span.end() && value->is_number_integer() ? value->get<int>() : -1;
                };
                if (!span.is_object()) {
                    return bad("hours");
                }
                const CastingRules::Hours read{
                    .from = whole("from"), .to = whole("to"), .text = whole("text")};
                if (read.from < 0 || read.from > 23 || read.to < 0 || read.to > 23 || read.text < 0) {
                    return bad("hours");
                }
                out.hours[spell].push_back(read);
            }
            if (out.hours[spell].empty()) {
                return bad("hours");
            }
        }
    }
    if (auto wrong = readOptionalParts(c, source, out)) {
        return *std::move(wrong);
    }
    if (const auto recovers = c.find("refusedRecovers"); recovers != c.end()) {
        if (!recovers->is_array()) {
            return bad("refusedRecovers");
        }
        for (const auto& spell : *recovers) {
            if (!spell.is_number_integer()) {
                return bad("refusedRecovers");
            }
            out.refusedRecovers.insert(spell.get<int>());
        }
    }
    for (const auto& [name, into] :
         {std::pair{"outdoorsOnly", &out.outdoorsOnly}, std::pair{"indoorsOnly", &out.indoorsOnly},
          std::pair{"groundOnly", &out.groundOnly}}) {
        const auto only = c.find(name);
        if (only == c.end() && std::string_view(name) == "groundOnly") {
            continue; // may be absent
        }
        if (only == c.end() || !only->is_object()) {
            return bad(name);
        }
        for (const auto& [key, text] : only->items()) {
            int spell = 0;
            const auto parsed = std::from_chars(key.data(), key.data() + key.size(), spell);
            if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() ||
                !text.is_number_integer()) {
                return bad(name);
            }
            (*into)[spell] = text.get<int>();
        }
    }

    const auto damage = c.find("damage");
    if (damage == c.end() || !damage->is_object()) {
        return bad("damage");
    }
    for (const auto& [key, value] : damage->items()) {
        if (!value.is_object() || key.empty() ||
            !std::ranges::all_of(key, [](char ch) { return ch >= '0' && ch <= '9'; })) {
            return bad("damage");
        }
        CastingRules::Damage formula;
        for (const auto& [field, into] :
             {std::pair{"dice", &formula.dice}, std::pair{"levelDice", &formula.levelDice},
              std::pair{"sides", &formula.sides}, std::pair{"bonus", &formula.bonus},
              std::pair{"levelBonus", &formula.levelBonus}, std::pair{"percent", &formula.percent},
              std::pair{"levelPercent", &formula.levelPercent}}) {
            const auto part = value.find(field);
            if (part == value.end()) {
                continue;
            }
            if (!part->is_number_integer()) {
                return bad("damage");
            }
            *into = part->get<int>();
        }
        out.damage[std::stoi(key)] = formula;
    }

    const auto resistances = c.find("resistances");
    const auto other = c.find("otherResistance");
    if (resistances == c.end() || !resistances->is_object() ||
        !std::ranges::all_of(resistances->items(),
                             [](const auto& kind) { return kind.value().is_number_unsigned(); })) {
        return bad("resistances");
    }
    for (const auto& [key, value] : resistances->items()) {
        out.resistances[key] = value.get<std::size_t>();
    }
    if (other == c.end() || !other->is_number_unsigned()) {
        return bad("otherResistance");
    }
    out.otherResistance = other->get<std::size_t>();
    return out;
}

Result<CastingRules> loadCasting(const std::filesystem::path& file, const CharacterRules& characters) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseCasting(text.value(), file.generic_string(), characters);
}

std::vector<int> allSpells(const GuildRules& guilds) {
    std::vector<int> spells;
    for (int spell = 1; schoolOf(guilds, spell); ++spell) {
        spells.push_back(spell);
    }
    return spells;
}

void teachForChecks(const CharacterRules& characters, const GuildRules& guilds, Character& character,
                    std::span<const int> spells) {
    constexpr int kLevel = 10;
    constexpr int kPoints = 100;
    if (spells.empty()) {
        return;
    }
    character.skills.resize(std::max(character.skills.size(), characters.skills.size()));
    for (const int spell : spells) {
        const auto school = schoolOf(guilds, spell);
        if (!school || spell < 1) {
            continue;
        }
        const int skill = characters.skillIndex(guilds.schools.at(*school));
        if (skill < 0) {
            continue;
        }
        auto& level = character.skills.at(static_cast<std::size_t>(skill));
        level.level = std::max(level.level, kLevel);
        level.mastery = std::max(level.mastery, Mastery::Master);
        const auto known = static_cast<std::size_t>(spell - 1);
        character.spells.resize(std::max(character.spells.size(), known + 1));
        character.spells.at(known) = 1;
    }
    character.spellPoints = std::max(character.spellPoints, kPoints);
}

SpellPower spellPower(const CastingRules& rules, const CharacterRules& characters, const GuildRules& guilds,
                      const Character& character, int spell, std::span<const std::uint32_t> professions) {
    const auto school = schoolOf(guilds, spell);
    if (!school) {
        return {};
    }
    const int skill = characters.skillIndex(guilds.schools.at(*school));
    if (skill < 0 || static_cast<std::size_t>(skill) >= character.skills.size()) {
        return {};
    }
    const auto& base = character.skills.at(static_cast<std::size_t>(skill));
    if (base.mastery == Mastery::None) {
        return {};
    }
    int level = base.level;
    if (*school < rules.schoolSpecials.size()) {
        const auto special = rules.schoolSpecials.at(*school);
        for (std::size_t slot = 0; slot < character.equipment.size(); ++slot) {
            const auto* item = whole(character, slot);
            if (item != nullptr && item->special == special) {
                level += level / 2;
                break;
            }
        }
    }
    for (const auto& artifact : rules.artifacts) {
        if (std::ranges::find(artifact.schools, *school) == artifact.schools.end()) {
            continue;
        }
        if (std::ranges::any_of(artifact.slots, [&](std::size_t slot) {
                const auto* item = whole(character, slot);
                return item != nullptr && item->number == artifact.item;
            })) {
            level += level / 2;
        }
    }
    for (const auto profession : professions) {
        if (const auto added = rules.hirelings.find(profession); added != rules.hirelings.end()) {
            level += added->second;
        }
    }
    return {.level = level, .mastery = base.mastery};
}

int spellCost(const CastingRules& rules, const GuildRules& guilds, const data::SpellTable& spells, int spell,
              Mastery mastery, int hour, int minute) {
    const auto school = schoolOf(guilds, spell);
    const auto* found = spell > 0 ? spells.find(static_cast<std::uint32_t>(spell)) : nullptr;
    if (!school || found == nullptr || mastery == Mastery::None) {
        return 0;
    }
    if (minute == 0 && std::ranges::find(rules.freeAt, std::pair{*school, hour}) != rules.freeAt.end()) {
        return 0;
    }
    return found->cost.at(static_cast<std::size_t>(mastery) - 1);
}

int spellRecovery(const CastingRules& rules, int spell, SpellPower power) noexcept {
    if (spell < 1 || static_cast<std::size_t>(spell) > rules.recovery.size() ||
        power.mastery == Mastery::None) {
        return 0;
    }
    int recovery =
        rules.recovery[static_cast<std::size_t>(spell) - 1][static_cast<std::size_t>(power.mastery) - 1];
    if (const auto less = rules.recoveryLess.find(spell); less != rules.recoveryLess.end()) {
        recovery -= less->second * power.level;
    }
    return std::max(recovery, 0);
}

void hastenRecovery(const CastingRules& rules, int spell, SpellPower power, Character& target,
                    int ratePercent) noexcept {
    const auto sooner = rules.recoverySooner.find(spell);
    if (sooner == rules.recoverySooner.end()) {
        return;
    }
    constexpr int kWhole = 100;
    target.recovery = std::max(0, target.recovery - (sooner->second * power.level * ratePercent / kWhole));
}

std::optional<ItemCast> itemCast(const CastingRules& rules, const data::Item& item) {
    const bool scroll = item.equipStat == "Sscroll";
    if (!scroll && item.equipStat != "WeaponW") {
        return std::nullopt;
    }
    const auto own = rules.itemCasts.spells.find(static_cast<int>(item.number));
    const auto spell = own != rules.itemCasts.spells.end() ? std::optional(own->second) : namedSpell(item);
    if (!spell) {
        return std::nullopt;
    }
    const auto& casts = rules.itemCasts;
    return ItemCast{
        .spell = *spell,
        .power = {.level = scroll ? casts.scrollLevel : casts.wandLevel,
                  .mastery = static_cast<Mastery>(scroll ? casts.scrollMastery : casts.wandMastery)},
        .scroll = scroll};
}

std::optional<ItemCast> wandCast(const CastingRules& rules, const data::ItemTable& items,
                                 const Character& character) {
    const auto* worn = character.equipped(EquipmentSlot::MainHand);
    const auto* kind = worn != nullptr ? items.find(worn->number) : nullptr;
    if (kind == nullptr || (worn->flags & kBroken) != 0 || worn->charges <= 0) {
        return std::nullopt;
    }
    const auto cast = itemCast(rules, *kind);
    return cast && !cast->scroll ? cast : std::nullopt;
}

void spendCharge(const data::ItemTable& items, Character& character) {
    auto& slot = character.equipment.at(static_cast<std::size_t>(EquipmentSlot::MainHand));
    if (slot <= 0 || std::cmp_greater(slot, character.items.size())) {
        return;
    }
    auto& item = character.items[static_cast<std::size_t>(slot) - 1];
    const auto* kind = items.find(item.number);
    if (kind == nullptr || kind->equipStat != "WeaponW" || (item.flags & kBroken) != 0) {
        return;
    }
    if (--item.charges <= 0) {
        item = {};
        slot = 0;
    }
}

CastStart startCast(const CastingRules& rules, Character& character, int cost, float recoveryScale,
                    const Random& random) {
    if (character.spellPoints < cost) {
        return CastStart::NoPoints;
    }
    const bool cursed = rules.failCondition >= 0 &&
                        static_cast<std::size_t>(rules.failCondition) < character.conditions.size() &&
                        character.conditions.at(static_cast<std::size_t>(rules.failCondition)) != 0;
    if (cursed && std::cmp_less(random(100), rules.failPercent)) {
        character.spellPoints -= cost;
        const auto ticks = static_cast<int>(static_cast<float>(rules.failRecovery) * recoveryScale);
        character.recovery = std::max(character.recovery, ticks);
        return CastStart::Failed;
    }
    return CastStart::Ready;
}

const CastingRules::PortalTown* portalTown(const CastingRules::TownPortal& portal, int lastTown) noexcept {
    const auto of = [&](int row) -> const CastingRules::PortalTown* {
        const auto found =
            std::ranges::find_if(portal.towns, [row](const auto& town) { return town.mapStats == row; });
        return found != portal.towns.end() ? &*found : nullptr;
    };
    const auto* town = of(lastTown);
    return town != nullptr ? town : of(portal.defaultTown);
}

bool portalAllowed(Mastery mastery, bool indoor) noexcept {
    return mastery != Mastery::None && (mastery != Mastery::Basic || !indoor);
}

std::size_t beaconSlots(const CastingRules::LloydsBeacon& beacon, Mastery mastery) noexcept {
    if (mastery == Mastery::None) {
        return 0;
    }
    const int slots = beacon.slots.at(static_cast<std::size_t>(mastery) - 1);
    return std::min(static_cast<std::size_t>(std::max(0, slots)), Character::kBeacons);
}

std::int64_t beaconTicks(const CastingRules::LloydsBeacon& beacon, Mastery mastery, int level,
                         std::int64_t ticksPerMinute) noexcept {
    if (mastery == Mastery::None) {
        return 0;
    }
    constexpr std::int64_t kSecondsPerMinute = 60;
    return beacon.seconds.at(static_cast<std::size_t>(mastery) - 1) * level * ticksPerMinute /
           kSecondsPerMinute;
}

bool beaconAllowed(const CastingRules::LloydsBeacon& beacon, std::string_view file) noexcept {
    return std::ranges::none_of(beacon.refusedMaps, [file](const std::string& map) {
        return std::ranges::equal(map, file, [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
        });
    });
}

BeaconTimeLeft beaconTimeLeft(std::int64_t ticks, std::int64_t ticksPerMinute) noexcept {
    constexpr std::int64_t kMinutesPerHour = 60;
    constexpr std::int64_t kHoursPerDay = 24;
    const std::int64_t hours = std::max<std::int64_t>(0, ticks) / (ticksPerMinute * kMinutesPerHour);
    // At the day's last hour already a day (read from the exe).
    if (hours + 1 < kHoursPerDay) {
        return {.count = hours + 1, .days = false};
    }
    return {.count = (hours / kHoursPerDay) + 1, .days = true};
}

bool damaging(const CastingRules& rules, int spell) noexcept {
    return rules.damaging.contains(spell);
}

bool castAtClick(const CastingRules& rules, int spell) noexcept {
    return rules.clickCasts.contains(spell);
}

std::uint16_t spellObject(const CastingRules& rules, const GuildRules& guilds, int spell) noexcept {
    const auto school = schoolOf(guilds, spell);
    if (!school) {
        return 0;
    }
    const int place = (spell - 1) % guilds.spellsPerSchool;
    return static_cast<std::uint16_t>(rules.objectBase + (static_cast<int>(*school) * rules.objectSchool) +
                                      (place * rules.objectStep));
}

std::uint32_t spellSound(const CastingRules& rules, const GuildRules& guilds, int spell) noexcept {
    const auto school = schoolOf(guilds, spell);
    if (!school) {
        return 0;
    }
    const int place = (spell - 1) % guilds.spellsPerSchool;
    return static_cast<std::uint32_t>(rules.soundBase + (static_cast<int>(*school) * rules.soundSchool) +
                                      (place * rules.soundStep));
}

bool castOnPick(const CastingRules& rules, int spell, Mastery mastery) noexcept {
    if (rules.picked.contains(spell)) {
        return true;
    }
    const auto found = rules.enchantments.find(spell);
    return found != rules.enchantments.end() && !found->second.party &&
           static_cast<int>(mastery) < found->second.allFrom;
}

bool enchant(const CastingRules& rules, int spell, SpellPower power, std::size_t caster,
             std::span<Character> party, std::optional<std::size_t> target, Buffs& partyBuffs,
             std::int64_t now, std::int64_t ticksPerMinute) {
    constexpr std::int64_t kSecondsPerMinute = 60;
    if (power.mastery == Mastery::None) {
        return false;
    }
    const auto m = static_cast<std::size_t>(power.mastery) - 1;
    // `lasting`: the level its duration is of; `perLevel`: its power a level.
    const auto put = [&](const CastingRules::Enchantment& e, int lasting, int perLevel, bool onAll) {
        const std::int64_t seconds =
            e.duration.at(m) + (static_cast<std::int64_t>(lasting) * e.durationPerLevel.at(m));
        const Buff buff{.expires = now + (seconds * ticksPerMinute / kSecondsPerMinute),
                        .power = e.power.at(m) + (power.level * perLevel),
                        .mastery = static_cast<int>(power.mastery),
                        .caster = static_cast<int>(caster) + 1};
        if (e.party) {
            for (const auto slot : e.slots) {
                putBuff(partyBuffs.at(slot), buff);
            }
            return;
        }
        for (std::size_t i = 0; i < party.size(); ++i) {
            auto& one = party[i];
            if ((!onAll && target != i) || (e.notWeak && one.conditions.at(rules.weak) != 0)) {
                continue;
            }
            for (const auto slot : e.slots) {
                putBuff(one.buffs.at(slot), buff);
            }
        }
    };
    if (const auto all = rules.together.find(spell); all != rules.together.end()) {
        for (const int each : all->second.spells) {
            if (const auto e = rules.enchantments.find(each); e != rules.enchantments.end()) {
                const auto& perLevel = e->second.powerPerLevel;
                const bool grows =
                    std::ranges::adjacent_find(perLevel, std::ranges::not_equal_to{}) != perLevel.end();
                const int times = all->second.times.at(m);
                put(e->second, power.level * times, grows ? times : perLevel.at(m), true);
            }
        }
        return true;
    }
    const auto e = rules.enchantments.find(spell);
    if (e == rules.enchantments.end()) {
        return false;
    }
    put(e->second, power.level, e->second.powerPerLevel.at(m),
        static_cast<int>(power.mastery) >= e->second.allFrom);
    return true;
}

bool enchantAll(const CastingRules& rules, int spell, const Buff& buff, std::span<Character> party,
                Buffs& partyBuffs) {
    const auto e = rules.enchantments.find(spell);
    if (e == rules.enchantments.end()) {
        return false;
    }
    for (const auto slot : e->second.slots) {
        if (e->second.party) {
            putBuff(partyBuffs.at(slot), buff);
            continue;
        }
        for (auto& one : party) {
            putBuff(one.buffs.at(slot), buff);
        }
    }
    return true;
}

bool healBy(const CastingRules& rules, Character& target, int amount, int fullHitPoints) {
    if (std::ranges::any_of(rules.unhealed, [&](std::size_t c) { return target.conditions.at(c) != 0; })) {
        return false;
    }
    target.hitPoints = std::min(target.hitPoints + amount, std::max(target.hitPoints, fullHitPoints));
    if (target.hitPoints > 0) {
        target.conditions.at(rules.comesTo) = 0;
    }
    return true;
}

Enchanted enchant(const CastingRules::Enchanting& rules, SpellPower power, CharacterItem& item,
                  const data::Item& kind, int value, const data::StandardBonusTable& standard,
                  const data::SpecialBonusTable& special, const Random& random) {
    const auto group = bonusGroupOf(kind);
    const bool weapon = group && (*group == data::BonusGroup::Weapon1 ||
                                  *group == data::BonusGroup::Weapon2 || *group == data::BonusGroup::Missile);
    const int mastery = static_cast<int>(power.mastery);
    if (power.mastery == Mastery::None || !group || item.number > rules.most || item.bonus != 0 ||
        item.bonusStrength != 0 || item.special != 0 || (item.flags & kBroken) != 0 ||
        (weapon && mastery < rules.weaponMastery)) {
        return {};
    }
    constexpr std::size_t kHundred = 100;
    const bool cheap = value < (weapon ? rules.leastWeapon : rules.least);
    if (std::cmp_greater_equal(random(kHundred), rules.chance * power.level) || cheap) {
        item.flags |= kBroken;
        return {.kind = cheap ? Enchanted::Kind::TooCheap : Enchanted::Kind::Broken};
    }
    const auto column = static_cast<std::size_t>(*group);
    const auto at = static_cast<std::size_t>(mastery) - 1;
    // A special bonus: a weapon's always, else a roll; among those of the
    // levels allowed with a chance for the kind, a roll below their sum,
    // the first whose running sum passes it.
    const int percent = rules.specialPercent.at(at);
    if (weapon ||
        (percent > 0 && std::cmp_greater_equal(random(kHundred), static_cast<int>(kHundred) - percent))) {
        std::vector<std::size_t> rows;
        int total = 0;
        for (std::size_t row = 0; row < special.bonuses.size(); ++row) {
            const auto& bonus = special.bonuses[row];
            const int chance = bonus.chance.at(column);
            if (rules.specialLevels.find(bonus.level) != std::string::npos && chance > 0) {
                rows.push_back(row);
                total += chance;
            }
        }
        if (rows.empty()) {
            return {};
        }
        const auto roll = static_cast<int>(random(static_cast<std::size_t>(total))) + 1;
        int sum = 0;
        for (const auto row : rows) {
            sum += special.bonuses[row].chance.at(column);
            if (sum >= roll) {
                item.special = static_cast<std::int32_t>(row) + 1;
                break;
            }
        }
        return {.kind = Enchanted::Kind::Enchanted};
    }
    // A standard bonus: a roll below the sum of the kind's chances, the
    // first whose running sum is not below it; its strength in the range
    // of the treasure level.
    int total = 0;
    for (const auto& bonus : standard.bonuses) {
        total += bonus.chance.at(column);
    }
    if (total <= 0 || standard.bonuses.empty()) {
        return {};
    }
    const auto roll = static_cast<int>(random(static_cast<std::size_t>(total)));
    std::size_t row = 0;
    int sum = standard.bonuses[0].chance.at(column);
    while (sum < roll && row + 1 < standard.bonuses.size()) {
        ++row;
        sum += standard.bonuses[row].chance.at(column);
    }
    const auto& range =
        standard.ranges.at(static_cast<std::size_t>(
                               std::clamp(rules.levels.at(at), 1, static_cast<int>(data::kTreasureLevels))) -
                           1);
    item.bonus = static_cast<std::int32_t>(row) + 1;
    item.bonusStrength =
        range.minimum +
        static_cast<int>(random(static_cast<std::size_t>(std::max(1, range.maximum - range.minimum + 1))));
    return {.kind = Enchanted::Kind::Enchanted};
}

Gilded gild(const CastingRules& rules, int spell, SpellPower power, CharacterItem& item, int value,
            const Random& random) {
    const auto found = rules.gildings.find(spell);
    if (found == rules.gildings.end() || power.mastery == Mastery::None ||
        item.number >= found->second.below || (item.flags & kBroken) != 0) {
        return {};
    }
    constexpr std::size_t kHundred = 100;
    if (std::cmp_less(random(kHundred), found->second.chance * power.level)) {
        const auto percent = found->second.percent.at(static_cast<std::size_t>(power.mastery) - 1);
        return {.kind = Gilded::Kind::Gold, .gold = value * percent / static_cast<int>(kHundred)};
    }
    item.flags |= kBroken;
    return {.kind = Gilded::Kind::Broken};
}

int foodMade(const CastingRules& rules, int spell, SpellPower power) noexcept {
    const auto food = rules.foods.find(spell);
    if (food == rules.foods.end() || power.mastery == Mastery::None) {
        return 0;
    }
    constexpr int kTen = 10;
    return 1 + (power.level * food->second.perTen.at(static_cast<std::size_t>(power.mastery) - 1) / kTen);
}

void intervene(const CastingRules& rules, int spell, std::size_t caster, std::span<Character> party,
               std::span<const int> fullHitPoints, std::span<const int> fullSpellPoints) {
    const auto found = rules.interventions.find(spell);
    if (found == rules.interventions.end()) {
        return;
    }
    for (std::size_t i = 0; i < party.size(); ++i) {
        auto& one = party[i];
        one.conditions = {};
        one.hitPoints = std::max(one.hitPoints, i < fullHitPoints.size() ? fullHitPoints[i] : 0);
        one.spellPoints = std::max(one.spellPoints, i < fullSpellPoints.size() ? fullSpellPoints[i] : 0);
    }
    if (caster < party.size()) {
        auto& one = party[caster];
        one.ageBonus =
            std::min(one.ageBonus + found->second.years, std::max(one.ageBonus, found->second.most));
    }
}

bool castsLeftToday(const CastingRules& rules, const Character& caster, int spell, Mastery mastery) {
    const auto most = rules.perDay.find(spell);
    if (most == rules.perDay.end() || mastery == Mastery::None) {
        return true;
    }
    const auto cast = caster.castsToday.find(spell);
    return cast == caster.castsToday.end() ||
           cast->second < most->second.at(static_cast<std::size_t>(mastery) - 1);
}

bool mend(const CastingRules& rules, int spell, SpellPower power, Character& target, int fullHitPoints,
          std::int64_t now, std::int64_t ticksPerMinute, const Random& random) {
    if (power.mastery == Mastery::None) {
        return false;
    }
    const auto m = static_cast<std::size_t>(power.mastery) - 1;
    if (const auto heal = rules.heals.find(spell); heal != rules.heals.end()) {
        const auto& h = heal->second;
        if (std::ranges::any_of(rules.unhealed,
                                [&](std::size_t c) { return target.conditions.at(c) != 0; })) {
            return false;
        }
        int amount = h.bonus.at(m) + (h.perLevel * power.level);
        for (int i = 0; i < h.dice && h.sides > 0; ++i) {
            amount += static_cast<int>(random(static_cast<std::size_t>(h.sides))) + 1;
        }
        return healBy(rules, target, amount, fullHitPoints);
    }
    const auto cure = rules.cures.find(spell);
    if (cure == rules.cures.end()) {
        return false;
    }
    const auto& c = cure->second;
    constexpr std::int64_t kSecondsPerMinute = 60;
    const std::int64_t window =
        static_cast<std::int64_t>(c.window.at(m)) * power.level * ticksPerMinute / kSecondsPerMinute;
    bool changed = false;
    for (const auto condition : c.conditions) {
        auto& began = target.conditions.at(condition);
        if (began != 0 && now - began < window) {
            began = 0;
            changed = true;
            if (c.raisesTo > 0) {
                target.hitPoints = std::max(target.hitPoints, c.raisesTo);
                target.conditions.at(rules.comesTo) = 0;
            }
        }
    }
    if (c.weakens) {
        target.conditions.at(rules.weak) = std::max<std::int64_t>(now, 1);
        changed = true;
    }
    return changed;
}

void shareLife(const CastingRules& rules, int spell, SpellPower power, std::span<Character> party,
               std::span<const int> full, std::span<const std::uint8_t> able) {
    const auto shared = rules.shared.find(spell);
    if (shared == rules.shared.end() || power.mastery == Mastery::None) {
        return;
    }
    int pool = shared->second.at(static_cast<std::size_t>(power.mastery) - 1) * power.level;
    int count = 0;
    for (std::size_t i = 0; i < party.size() && i < able.size(); ++i) {
        if (able[i] != 0) {
            pool += party[i].hitPoints;
            ++count;
        }
    }
    if (count == 0) {
        return;
    }
    for (std::size_t i = 0; i < party.size() && i < able.size() && i < full.size(); ++i) {
        if (able[i] != 0) {
            party[i].hitPoints = std::min(pool / count, full[i]);
        }
    }
}

int showerCount(const CastingRules& rules, int spell, Mastery mastery) noexcept {
    const auto shower = rules.showers.find(spell);
    if (shower == rules.showers.end() || mastery == Mastery::None) {
        return 0;
    }
    return shower->second.at(static_cast<std::size_t>(mastery) - 1);
}

int areaRadius(const CastingRules& rules, int spell, Mastery mastery) noexcept {
    const auto area = rules.areas.find(spell);
    if (area == rules.areas.end() || mastery == Mastery::None) {
        return 0;
    }
    return area->second.radius.at(static_cast<std::size_t>(mastery) - 1);
}

bool castAtHour(const CastingRules& rules, int spell, int hour) noexcept {
    const auto found = rules.hours.find(spell);
    if (found == rules.hours.end()) {
        return true;
    }
    return std::ranges::any_of(found->second, [hour](const CastingRules::Hours& span) {
        return span.from <= span.to ? hour >= span.from && hour < span.to
                                    : hour >= span.from || hour < span.to;
    });
}

int fanCount(const CastingRules& rules, int spell, Mastery mastery) noexcept {
    const auto fan = rules.fans.find(spell);
    if (fan == rules.fans.end() || mastery == Mastery::None) {
        return 0;
    }
    return fan->second.counts.at(static_cast<std::size_t>(mastery) - 1);
}

float burstRadius(const CastingRules& rules, int spell, Mastery mastery) noexcept {
    if (!rules.areaBursts.contains(spell)) {
        return 0.0f;
    }
    const auto own = rules.burstRadii.find(spell);
    if (own == rules.burstRadii.end() || mastery == Mastery::None) {
        return rules.burstRadius;
    }
    return static_cast<float>(own->second.at(static_cast<std::size_t>(mastery) - 1));
}

float missileHeight(const CastingRules& rules, int spell) noexcept {
    return rules.halfHeight.contains(spell) ? rules.highHeight : rules.missileHeight;
}

int spellDamage(const CastingRules& rules, int spell, int level, int hitPoints, const Random& random) {
    const auto found = rules.damage.find(spell);
    if (found == rules.damage.end()) {
        return 0;
    }
    const auto& formula = found->second;
    if (formula.percent != 0 || formula.levelPercent != 0) {
        return (formula.percent + (formula.levelPercent * level)) * hitPoints / 100;
    }
    int damage = formula.bonus + (formula.levelBonus * level);
    const int dice = formula.dice + (formula.levelDice * std::max(level, 0));
    for (int i = 0; i < dice && formula.sides > 0; ++i) {
        damage += static_cast<int>(random(static_cast<std::size_t>(formula.sides))) + 1;
    }
    return damage;
}

int spellHarmKind(const CastingRules& rules, std::string_view kind) {
    std::string lower(kind);
    std::ranges::transform(lower, lower.begin(), [](char ch) {
        return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
    });
    const auto found = rules.harmKinds.find(lower);
    return found != rules.harmKinds.end() ? found->second : 0;
}

std::optional<std::size_t> spellResistance(const CastingRules& rules, int spell, std::string_view kind) {
    if (rules.unresisted.contains(spell)) {
        return std::nullopt;
    }
    std::string lower(kind);
    std::ranges::transform(lower, lower.begin(), [](char ch) {
        return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
    });
    const auto found = rules.resistances.find(lower);
    return found != rules.resistances.end() ? found->second : rules.otherResistance;
}

float farClickReach(const CastingRules& rules, SpellPower power) noexcept {
    constexpr float kAnywhere = 1.0e9f;
    const int mastery = static_cast<int>(power.mastery);
    if (!rules.farReach || mastery >= rules.farReach->anywhereFrom) {
        return kAnywhere;
    }
    return rules.farReach->hand + (rules.farReach->perStrength * static_cast<float>(power.level * mastery));
}

} // namespace mm6r::rules
