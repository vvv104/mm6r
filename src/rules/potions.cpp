#include "mm6r/rules/potions.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <stdexcept>
#include <string>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

// Thrown inside parsePotions alone, where the JSON library throws too.
std::size_t conditionOf(const CharacterRules& characters, const nlohmann::json& key) {
    const auto found = std::ranges::find(characters.conditions, key.get<std::string>(), &ConditionDef::key);
    if (found == characters.conditions.end()) {
        throw std::invalid_argument("no such condition");
    }
    return static_cast<std::size_t>(found - characters.conditions.begin());
}

Statistic statisticIn(const nlohmann::json& key) {
    const auto found = statisticOf(key.get<std::string>());
    if (!found) {
        throw std::invalid_argument("no such statistic");
    }
    return *found;
}

PotionRules::Effect effectOf(const CharacterRules& characters, const nlohmann::json& e) {
    PotionRules::Effect out;
    out.hitPoints = e.value("hitPoints", 0);
    out.spellPoints = e.value("spellPoints", 0);
    out.statistics = e.value("statistics", 0);
    out.armorClass = e.value("armorClass", 0);
    out.resistances = e.value("resistances", 0);
    out.level = e.value("level", 0);
    out.pastHitPoints = e.value("pastHitPoints", 0);
    out.pastSpellPoints = e.value("pastSpellPoints", 0);
    out.age = e.value("age", 0);
    out.raisesBy = e.value("raisesBy", 0);
    out.lowersBy = e.value("lowersBy", 0);
    out.rejuvenates = e.value("rejuvenates", false);
    if (const auto cures = e.find("cures"); cures != e.end()) {
        for (const auto& key : *cures) {
            out.cures.push_back(conditionOf(characters, key));
        }
    }
    if (const auto spared = e.find("curesAllBut"); spared != e.end()) {
        std::set<std::size_t> kept;
        for (const auto& key : *spared) {
            kept.insert(conditionOf(characters, key));
        }
        for (std::size_t c = 0; c < characters.conditions.size(); ++c) {
            if (!kept.contains(c)) {
                out.cures.push_back(c);
            }
        }
    }
    if (const auto condition = e.find("condition"); condition != e.end()) {
        out.condition = conditionOf(characters, *condition);
    }
    if (const auto buff = e.find("buff"); buff != e.end()) {
        out.buff = characters.buffs.slot(buff->get<std::string>());
        if (!out.buff) {
            throw std::invalid_argument("no such buff");
        }
    }
    if (const auto essence = e.find("essence"); essence != e.end()) {
        out.essence = essence->get<std::size_t>();
        if (*out.essence >= std::tuple_size_v<decltype(Character::essences)>) {
            throw std::invalid_argument("no such essence");
        }
    }
    if (const auto raises = e.find("raises"); raises != e.end()) {
        out.raises = statisticIn(*raises);
    }
    if (const auto lowers = e.find("lowers"); lowers != e.end()) {
        for (const auto& key : *lowers) {
            out.lowers.push_back(statisticIn(key));
        }
    }
    return out;
}

} // namespace

Result<PotionRules> parsePotions(std::string_view json, std::string_view source,
                                 const CharacterRules& characters) {
    const auto where = std::format("{}: potions", source);
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    const auto entry = root.is_object() ? root.find("potions") : root.end();
    if (!root.is_object() || entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", where);
    }
    const auto& p = *entry;
    PotionRules out;
    try {
        for (const auto& [item, effect] : p.at("effects").items()) {
            out.effects[std::stoi(item)] = effectOf(characters, effect);
        }
        const auto& buff = p.at("buff");
        out.buffPower = buff.at("power").get<int>();
        out.buffMastery = static_cast<Mastery>(buff.at("mastery").get<int>());
        out.buffMinutes = buff.at("minutes").get<std::int64_t>();
        out.leastStatistic = p.at("leastStatistic").get<int>();
        for (const auto& key : p.at("unhealed")) {
            out.unhealed.insert(conditionOf(characters, key));
        }
        out.unconscious = conditionOf(characters, "unconscious");
        out.eradicated = conditionOf(characters, "eradicated");
        out.recovery = p.at("recovery").get<int>();
        const auto& mixing = p.at("mixing");
        out.bottle = mixing.at("bottle").get<int>();
        out.otherBottles = mixing.at("otherBottles").get<std::pair<int, int>>();
        out.mixed = mixing.at("mixed").get<std::pair<int, int>>();
        out.noteBelow = mixing.at("noteBelow").get<int>();
        out.harmKind = mixing.at("harmKind").get<int>();
        out.breakable = mixing.at("breakable").get<int>();
        out.burst = mixing.at("burst").get<std::uint16_t>();
        out.burstAhead = mixing.at("burstAhead").get<float>();
        const auto& mishaps = mixing.at("mishaps");
        for (std::size_t i = 0; i < out.mishaps.size(); ++i) {
            const auto& m = mishaps.at(i);
            out.mishaps.at(i) = {.least = m.value("least", 0),
                                 .most = m.value("most", 0),
                                 .breaks = m.value("breaks", 0),
                                 .eradicates = m.value("eradicates", false)};
            if (out.mishaps.at(i).most < out.mishaps.at(i).least) {
                return makeError("a mishap's most is less than its least", where);
            }
        }
    } catch (const std::exception& e) {
        return makeError(std::format("does not read: {}", e.what()), where);
    }
    return out;
}

bool drink(const PotionRules& rules, int item, Character& character, int fullHitPoints, int fullSpellPoints,
           std::int64_t now, std::int64_t ticksPerMinute) {
    const auto found = rules.effects.find(item);
    if (found == rules.effects.end()) {
        return false;
    }
    const auto& e = found->second;
    const auto set = [&character](std::size_t c) { return character.conditions.at(c) != 0; };
    const auto wakes = [&] {
        if (character.hitPoints > 0) {
            character.conditions.at(rules.unconscious) = 0;
        }
    };
    if (e.hitPoints > 0 && std::ranges::none_of(rules.unhealed, set)) {
        character.hitPoints = std::min(character.hitPoints + e.hitPoints, fullHitPoints);
        wakes();
    }
    if (e.spellPoints > 0) {
        character.spellPoints = std::min(character.spellPoints + e.spellPoints, fullSpellPoints);
    }
    if (e.statistics > 0) {
        character.statisticBonuses.fill(e.statistics);
    }
    if (e.armorClass > 0) {
        character.armorClassBonus = e.armorClass;
    }
    if (e.resistances > 0) {
        character.resistanceBonuses.fill(e.resistances);
    }
    if (e.level > 0) {
        character.levelBonus = e.level;
    }
    for (const auto c : e.cures) {
        character.conditions.at(c) = 0;
    }
    if (e.condition && !set(*e.condition)) {
        character.conditions.at(*e.condition) = now;
    }
    if (e.buff) {
        putBuff(character.buffs.at(*e.buff), {.expires = now + (rules.buffMinutes * ticksPerMinute),
                                              .power = rules.buffPower,
                                              .mastery = static_cast<int>(rules.buffMastery)});
    }
    const bool past = e.pastHitPoints > 0 || e.pastSpellPoints > 0;
    bool took = !past;
    if (e.pastHitPoints > 0 && character.hitPoints <= fullHitPoints) {
        character.hitPoints += e.pastHitPoints;
        wakes();
        took = true;
    }
    if (e.pastSpellPoints > 0 && character.spellPoints <= fullSpellPoints) {
        character.spellPoints += e.pastSpellPoints;
        took = true;
    }
    if (took) {
        character.ageBonus += e.age;
    }
    if (!e.essence || !std::exchange(character.essences.at(*e.essence), true)) {
        if (e.raises) {
            character.statistics.at(static_cast<std::size_t>(*e.raises)) += e.raisesBy;
        }
        for (const auto s : e.lowers) {
            auto& value = character.statistics.at(static_cast<std::size_t>(s));
            value = std::max(value - e.lowersBy, rules.leastStatistic);
        }
    }
    if (e.rejuvenates) {
        character.ageBonus = 0;
    }
    return true;
}

int mixedAs(const PotionRules& rules, int item) noexcept {
    return item >= rules.otherBottles.first && item <= rules.otherBottles.second ? rules.bottle : item;
}

bool mayMix(const PotionRules& rules, int held, int target) noexcept {
    const auto among = [&rules](int item) { return item >= rules.mixed.first && item <= rules.mixed.second; };
    return held != rules.bottle && among(held) && among(target);
}

void breakByMishap(const PotionRules& rules, const PotionRules::Mishap& mishap, Character& character,
                   const Random& random) {
    std::vector<CharacterItem*> breakable;
    for (auto& item : character.items) {
        if (item.number > 0 && item.number <= rules.breakable) {
            breakable.push_back(&item);
        }
    }
    if (mishap.breaks < 0) {
        for (auto* item : breakable) {
            item->flags |= kBroken;
        }
        return;
    }
    // Picked each time among them all, so the same one may be picked again
    // (read from the exe).
    for (int i = 0; i < mishap.breaks && !breakable.empty(); ++i) {
        breakable.at(random(breakable.size()))->flags |= kBroken;
    }
}

} // namespace mm6r::rules
