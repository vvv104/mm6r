#include "mm6r/rules/combat.h"

#include <glm/trigonometric.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <utility>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

std::optional<Mastery> masteryNamed(std::string_view name) {
    if (name == "basic") {
        return Mastery::Basic;
    }
    if (name == "expert") {
        return Mastery::Expert;
    }
    if (name == "master") {
        return Mastery::Master;
    }
    return std::nullopt;
}

int conditionIndex(const CharacterRules& characters, std::string_view key) {
    const auto found = std::ranges::find(characters.conditions, key, &ConditionDef::key);
    return found == characters.conditions.end() ? -1
                                                : static_cast<int>(found - characters.conditions.begin());
}

} // namespace

Result<CombatRules> parseCombat(std::string_view json, std::string_view source,
                                const CharacterRules& characters) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    CombatRules out;
    const auto entry = root.find("combat");
    if (entry == root.end()) {
        return out;
    }
    const auto where = std::format("{}: combat", source);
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
    const auto flag = [&](const char* key, bool& into) {
        const auto found = entry->find(key);
        if (found == entry->end() || !found->is_boolean()) {
            return false;
        }
        into = found->get<bool>();
        return true;
    };
    const auto text = [&](const char* key, std::string& into) {
        const auto found = entry->find(key);
        if (found == entry->end() || !found->is_string()) {
            return false;
        }
        into = found->get<std::string>();
        return true;
    };
    std::string miss;
    std::string weak;
    std::string tripleMastery;
    std::string moreArrowsMastery;
    std::string nextTie;
    const auto recovery = entry->find("recovery");
    const auto ease = entry->find("armorEase");
    const auto quicker = entry->find("quickerSkills");
    const auto blockers = entry->find("sharerBlockers");
    const auto treasureKinds = entry->find("treasureKinds");
    if (!number("meleeReach", out.meleeReach) || !number("hitBase", out.hitBase) ||
        !number("hitSpread", out.hitSpread) || !number("attackTimes", out.attackTimes) ||
        !number("resistBase", out.resistBase) || !number("immune", out.immune) ||
        !number("halvings", out.halvings) || !number("unarmed", out.unarmed) ||
        !number("leastRecovery", out.leastRecovery) || !number("recoveryScale", out.recoveryScale) ||
        !number("missPercent", out.missPercent) || !number("tripleTimes", out.tripleTimes) ||
        !number("learningBase", out.learningBase) || !text("missCondition", miss) ||
        !text("weakCondition", weak) || !text("tripleSkill", out.tripleSkill) ||
        !text("tripleMastery", tripleMastery) || !text("learningSkill", out.learningSkill) ||
        recovery == entry->end() || !recovery->is_object() || ease == entry->end() || !ease->is_array() ||
        ease->size() != out.armorEase.size() || quicker == entry->end() || !quicker->is_array() ||
        blockers == entry->end() || !blockers->is_array() || !number("searchReach", out.searchReach) ||
        !number("bodyStays", out.bodyStays) || treasureKinds == entry->end() || !treasureKinds->is_object() ||
        !number("arrow", out.arrow) || !number("arrowHeight", out.arrowHeight) ||
        !number("aimHeight", out.aimHeight) || !number("arrowRise", out.arrowRise) ||
        !text("moreArrowsSkill", out.moreArrowsSkill) || !text("moreArrowsMastery", moreArrowsMastery) ||
        !number("moreArrows", out.moreArrows) || !number("aimReach", out.aimReach) ||
        !number("aimCone", out.aimCone) || !number("aimHold", out.aimHold) ||
        !number("aimMargin", out.aimMargin) || !number("sightAspect", out.sightAspect) ||
        !number("alarmNear", out.alarmNear) || !number("alarmClose", out.alarmClose) ||
        !flag("alarmAtReach", out.alarmAtReach) || !text("nextTieBonus", nextTie)) {
        return makeError(
            "meleeReach, hitBase, hitSpread, attackTimes, resistBase, immune, halvings, recovery, "
            "unarmed, armorEase (3), quickerSkills, leastRecovery, recoveryScale, missCondition, "
            "missPercent, weakCondition, tripleSkill, tripleMastery, tripleTimes, "
            "sharerBlockers, learningSkill, learningBase, searchReach, treasureKinds, bodyStays, arrow, "
            "arrowHeight, aimHeight, arrowRise, moreArrowsSkill, moreArrowsMastery, moreArrows, aimReach, "
            "aimCone, aimHold, aimMargin, sightAspect, alarmNear, alarmClose, alarmAtReach and nextTieBonus "
            "are required",
            where);
    }
    if (entry->contains("leadShots") && !flag("leadShots", out.leadShots)) {
        return makeError("leadShots is true or false", where);
    }
    out.aimCone = glm::radians(out.aimCone);
    out.aimHold = glm::radians(out.aimHold);
    out.aimMargin = glm::radians(out.aimMargin);
    for (const auto& [skill, ticks] : recovery->items()) {
        if (!ticks.is_number_integer()) {
            return makeError("recovery values are whole numbers", where);
        }
        out.recovery.emplace(skill, ticks.get<int>());
    }
    for (std::size_t i = 0; i < out.armorEase.size(); ++i) {
        if (!(*ease)[i].is_number_integer()) {
            return makeError("armorEase is of whole numbers", where);
        }
        out.armorEase.at(i) = (*ease)[i].get<int>();
    }
    for (const auto& [word, kind] : treasureKinds->items()) {
        if (!kind.is_number_integer()) {
            return makeError("treasureKinds are item kinds", where);
        }
        out.treasureKinds.emplace(word, kind.get<int>());
    }
    for (const auto& skill : *quicker) {
        if (!skill.is_string()) {
            return makeError("quickerSkills are skill keys", where);
        }
        out.quickerSkills.push_back(skill.get<std::string>());
    }
    for (const auto& blocker : *blockers) {
        const int index = blocker.is_string() ? conditionIndex(characters, blocker.get<std::string>()) : -1;
        if (index < 0) {
            return makeError("sharerBlockers are condition keys", where);
        }
        out.sharerBlockers.push_back(index);
    }
    if (const auto left = entry->find("leftHand"); left != entry->end()) {
        for (const auto& [skill, from] : left->items()) {
            const auto mastery = from.is_string() ? masteryNamed(from.get<std::string>()) : std::nullopt;
            if (!mastery || characters.skillIndex(skill) < 0) {
                return makeError("leftHand has a mastery by skill key", where);
            }
            out.leftHand.emplace(skill, *mastery);
        }
    }
    if (const auto blaster = entry->find("blaster"); blaster != entry->end()) {
        try {
            out.blaster = {.skill = blaster->at("skill").get<std::string>(),
                           .object = blaster->at("object").get<std::uint16_t>(),
                           .height = blaster->at("height").get<float>()};
        } catch (const nlohmann::json::exception&) {
            return makeError("blaster has a skill, an object and a height", where);
        }
    }
    out.missCondition = conditionIndex(characters, miss);
    out.weakCondition = conditionIndex(characters, weak);
    const auto mastery = masteryNamed(tripleMastery);
    const auto arrowsMastery = masteryNamed(moreArrowsMastery);
    if (out.missCondition < 0 || out.weakCondition < 0 || !mastery || !arrowsMastery) {
        return makeError("missCondition and weakCondition are condition keys, tripleMastery and "
                         "moreArrowsMastery basic, expert or master",
                         where);
    }
    out.tripleMastery = *mastery;
    out.moreArrowsMastery = *arrowsMastery;
    const auto tie = statisticOf(nextTie);
    if (!tie) {
        return makeError("nextTieBonus is a statistic key", where);
    }
    out.nextTieBonus = *tie;
    if (const auto stun = entry->find("stun"); stun != entry->end()) {
        try {
            out.stun.skills = stun->at("skills").get<std::vector<std::string>>();
            const auto stunMastery = masteryNamed(stun->at("mastery").get<std::string>());
            if (!stunMastery) {
                return makeError("stun.mastery is basic, expert or master", where);
            }
            out.stun.mastery = *stunMastery;
            out.stun.perLevel = stun->at("perLevel").get<int>();
            out.stun.plus = stun->at("plus").get<int>();
            out.stun.push = stun->at("push").get<float>();
        } catch (const std::exception&) {
            return makeError("stun has skills, a mastery, perLevel, plus and push", where);
        }
    }
    if (const auto bands = entry->find("shotBands"); bands != entry->end()) {
        try {
            for (const auto& [band, percent] : bands->items()) {
                out.shotBands[std::stoi(band)] = percent.get<int>();
            }
        } catch (const std::exception&) {
            return makeError("shotBands gives each band its percent", where);
        }
    }
    if (const auto push = entry->find("push"); push != entry->end()) {
        try {
            out.push = {.speed = push->at("speed").get<float>(),
                        .share = push->at("share").get<int>(),
                        .most = push->at("most").get<int>(),
                        .forceResistance = push->at("forceResistance").get<std::size_t>(),
                        .forceRecovery = push->at("forceRecovery").get<int>()};
        } catch (const nlohmann::json::exception&) {
            return makeError("push has a speed, share, most, forceResistance and forceRecovery", where);
        }
    }
    if (const auto powers = entry->find("weaponPowers"); powers != entry->end()) {
        try {
            out.drainPart = powers->at("drainPart").get<int>();
            const auto bearers = [](const nlohmann::json& of) {
                return CombatRules::Bearers{.specials = of.at("specials").get<std::set<int>>(),
                                            .items = of.at("items").get<std::set<int>>()};
            };
            if (const auto slays = powers->find("slays"); slays != powers->end()) {
                out.slayTimes = slays->at("times").get<int>();
                for (const auto& [key, into] :
                     {std::pair{"specials", &out.slaySpecials}, std::pair{"items", &out.slayItems}}) {
                    for (const auto& [numbered, kinds] : slays->at(key).items()) {
                        (*into)[std::stoi(numbered)] = {.first = kinds.at(0).get<int>(),
                                                        .last = kinds.at(1).get<int>()};
                    }
                }
            }
            if (const auto swift = powers->find("swift"); swift != powers->end()) {
                out.swift = bearers(*swift);
                out.swiftRecovery = swift->at("recovery").get<int>();
            }
            if (const auto explodes = powers->find("explodes"); explodes != powers->end()) {
                out.explosion = {.bearers = bearers(*explodes),
                                 .object = explodes->at("object").get<std::uint16_t>(),
                                 .radius = explodes->at("radius").get<float>(),
                                 .sight = explodes->at("sight").get<float>()};
            }
            for (const auto& [key, into] :
                 {std::pair{"specials", &out.specialPowers}, std::pair{"items", &out.itemPowers}}) {
                for (const auto& [numbered, power] : powers->at(key).items()) {
                    WeaponPower one;
                    if (power.is_string()) {
                        one.drains = power == "drains";
                        one.force = power == "force";
                    } else {
                        one.element = power.at(0).get<std::string>();
                        one.least = power.at(1).get<int>();
                        one.most = power.at(2).get<int>();
                        one.resistance = powers->at("resistances").at(one.element).get<std::size_t>();
                    }
                    (*into)[std::stoi(numbered)] = one;
                }
            }
        } catch (const std::exception&) {
            return makeError("weaponPowers has a drainPart, resistances by element, and specials and items "
                             "each by its number [element, least, most], \"drains\" or \"force\"; slays, "
                             "swift and explodes have specials, items and their numbers",
                             where);
        }
        const auto wrong = [](const auto& one) {
            return one.second.most < one.second.least ||
                   (one.second.element.empty() && !one.second.drains && !one.second.force);
        };
        if (out.drainPart < 1 || std::ranges::any_of(out.specialPowers, wrong) ||
            std::ranges::any_of(out.itemPowers, wrong)) {
            return makeError(
                "weaponPowers: drainPart is at least 1, a power is known, its most no less than its least",
                where);
        }
    }
    return out;
}

bool hits(int armorClass, int attack, const CombatRules& rules, const Random& random, int bonus, int band) {
    const int spread = std::max(1, armorClass + rules.hitSpread + (attack * rules.attackTimes));
    const auto roll = static_cast<int>(random(static_cast<std::size_t>(spread)));
    constexpr int kWhole = 100;
    const auto harder = rules.shotBands.find(band);
    const int percent = harder != rules.shotBands.end() ? harder->second : kWhole;
    return (armorClass + rules.hitBase) * percent / kWhole <= roll + bonus;
}

bool spellHolds(int level, std::optional<int> resistance, const CombatRules& rules, const Random& random) {
    if (!resistance || *resistance >= rules.immune) {
        return false;
    }
    const auto spread = static_cast<std::size_t>(std::max(1, level + *resistance + rules.resistBase));
    return std::cmp_less(random(spread), rules.resistBase);
}

int resisted(int damage, std::optional<int> resistance, const CombatRules& rules, const Random& random) {
    if (!resistance || *resistance >= rules.immune) {
        return 0;
    }
    const auto spread = static_cast<std::size_t>(std::max(1, *resistance + rules.resistBase));
    int left = damage;
    for (int i = 0; i < rules.halvings; ++i) {
        if (std::cmp_less(random(spread), rules.resistBase)) {
            break;
        }
        left = damage >> (i + 1);
    }
    return left;
}

int experienceShare(int experience, int sharers, SkillLevel learning, const CombatRules& rules, int hired) {
    if (sharers <= 0) {
        return 0;
    }
    const int share = experience / sharers;
    int percent = hired;
    if (learning.level > 0 && learning.mastery != Mastery::None) {
        percent += rules.learningBase + (learning.level * static_cast<int>(learning.mastery));
    }
    return share + (percent * share / 100);
}

} // namespace mm6r::rules
