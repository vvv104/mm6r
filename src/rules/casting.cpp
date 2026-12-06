#include "mm6r/rules/casting.h"

#include "mm6r/data/spell_table.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <optional>
#include <string>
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

    const auto damaging = c.find("damaging");
    if (damaging == c.end() || !isIntegers(*damaging)) {
        return bad("damaging");
    }
    for (const auto& spell : *damaging) {
        out.damaging.insert(spell.get<int>());
    }
    return out;
}

Result<CastingRules> loadCasting(const std::filesystem::path& file, const CharacterRules& characters) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseCasting(text.value(), file.generic_string(), characters);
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

CastStart startCast(const CastingRules& rules, Character& character, int cost, float recoveryScale,
                    const Random& random) {
    if (character.spellPoints < cost) {
        return CastStart::NoPoints;
    }
    const bool cursed = rules.failCondition >= 0 &&
                        static_cast<std::size_t>(rules.failCondition) < character.conditions.size() &&
                        character.conditions.at(static_cast<std::size_t>(rules.failCondition)) != 0;
    if (cursed && static_cast<int>(random(100)) < rules.failPercent) {
        character.spellPoints -= cost;
        const auto ticks = static_cast<int>(static_cast<float>(rules.failRecovery) * recoveryScale);
        character.recovery = std::max(character.recovery, ticks);
        return CastStart::Failed;
    }
    return CastStart::Ready;
}

bool damaging(const CastingRules& rules, int spell) noexcept {
    return rules.damaging.contains(spell);
}

} // namespace mm6r::rules
