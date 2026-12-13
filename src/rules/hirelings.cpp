#include "mm6r/rules/hirelings.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <numeric>
#include <utility>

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

namespace {

// One of `actions`; false if it is not as it should be.
bool readAction(const nlohmann::json& object, HirelingAction& out) {
    const auto topic = object.find("topic");
    if (topic == object.end() || !topic->is_number_unsigned()) {
        return false;
    }
    out.topic = topic->get<std::size_t>();
    for (const auto& [name, value] : object.items()) {
        if (name == "heals" && value.is_boolean()) {
            out.heals = value.get<bool>();
        } else if (name == "cures" && value.is_boolean()) {
            out.cures = value.get<bool>();
        } else if (name == "food" && value.is_number_integer()) {
            out.food = value.get<std::int32_t>();
        } else if (name == "spell" && value.is_object()) {
            const auto whole = [&value](const char* key) {
                const auto found = value.find(key);
                return found != value.end() && found->is_number_integer() ? found->get<int>() : 0;
            };
            out.spell = HirelingAction::Spell{.number = whole("number"),
                                              .mastery = whole("mastery"),
                                              .power = whole("power"),
                                              .minutes = whole("minutes"),
                                              .spark = {}};
            if (const auto spark = value.find("spark"); spark != value.end() && spark->is_string()) {
                out.spell->spark = spark->get<std::string>();
            }
            if (out.spell->number <= 0) {
                return false;
            }
        } else if (name == "keeps" && value.is_array()) {
            for (const auto& condition : value) {
                if (!condition.is_number_unsigned()) {
                    return false;
                }
                out.keeps.push_back(condition.get<std::size_t>());
            }
        } else if (name != "topic") {
            return false;
        }
    }
    return true;
}

} // namespace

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
    // What some do once a day: {"mostFood": 14, "33": {"topic": 402, "food": 1}, ...}.
    if (const auto actions = entry->find("actions"); actions != entry->end()) {
        const auto where = at + ".actions";
        const auto most = actions->is_object() ? actions->find("mostFood") : actions->end();
        if (!actions->is_object() || most == actions->end() || !most->is_number_integer()) {
            return makeError("an object with mostFood is required", where);
        }
        out.mostFood = most->get<std::int32_t>();
        for (const auto& [key, fields] : actions->items()) {
            if (key == "mostFood") {
                continue;
            }
            std::uint32_t profession = 0;
            const auto* end = key.data() + key.size();
            HirelingAction action;
            if (std::from_chars(key.data(), end, profession).ptr != end || !fields.is_object() ||
                !readAction(fields, action)) {
                return makeError("a profession and what it does are required",
                                 std::format("{}.{}", where, key));
            }
            out.actions.emplace(profession, std::move(action));
        }
    }
    // The days of journeys: {"walkSet": {"5": 4}, "walkLess": {...}, ...}.
    if (const auto journeys = entry->find("journeyDays"); journeys != entry->end()) {
        const auto where = at + ".journeyDays";
        if (!journeys->is_object()) {
            return makeError("an object is required", where);
        }
        for (const auto& [name, map] :
             {std::pair<const char*, std::map<std::uint32_t, int>*>{"walkSet", &out.walkSet},
              {"walkLess", &out.walkLess},
              {"stableLess", &out.stableLess},
              {"boatLess", &out.boatLess}}) {
            const auto found = journeys->find(name);
            if (found == journeys->end() || !found->is_object()) {
                return makeError("an object of professions is required", std::format("{}.{}", where, name));
            }
            for (const auto& [key, days] : found->items()) {
                std::uint32_t profession = 0;
                const auto* end = key.data() + key.size();
                if (std::from_chars(key.data(), end, profession).ptr != end || !days.is_number_integer()) {
                    return makeError("an object of professions is required",
                                     std::format("{}.{}", where, name));
                }
                map->emplace(profession, days.get<int>());
            }
        }
        const auto boats = journeys->find("firstBoatHouse");
        const auto least = journeys->find("leastDays");
        if (boats == journeys->end() || !boats->is_number_unsigned() || least == journeys->end() ||
            !least->is_number_integer()) {
            return makeError("firstBoatHouse and leastDays are required", where);
        }
        out.firstBoatHouse = boats->get<std::uint32_t>();
        out.leastDays = least->get<int>();
    }
    // What some add to every character: {"46": {"weaponSkills": 2, ...}}.
    if (const auto party = entry->find("partyBonuses"); party != entry->end()) {
        const auto where = at + ".partyBonuses";
        if (!party->is_object()) {
            return makeError("an object of professions is required", where);
        }
        for (const auto& [key, fields] : party->items()) {
            std::uint32_t profession = 0;
            const auto* end = key.data() + key.size();
            if (std::from_chars(key.data(), end, profession).ptr != end || !fields.is_object()) {
                return makeError("an object of professions is required", where);
            }
            PartyBonuses adds;
            const std::array<std::pair<std::string_view, int*>, 6> named{{
                {"weaponSkills", &adds.weaponSkills},
                {"armorSkills", &adds.armorSkills},
                {"luck", &adds.luck},
                {"elementResistances", &adds.elementResistances},
                {"perception", &adds.perception},
                {"experience", &adds.experience},
            }};
            for (const auto& [name, value] : fields.items()) {
                const auto found = static_cast<std::size_t>(std::ranges::distance(
                    named.begin(),
                    std::ranges::find(named, std::string_view(name), [](const auto& n) { return n.first; })));
                int* target = found < named.size() ? named[found].second : nullptr;
                if (target == nullptr || !value.is_number_integer()) {
                    return makeError("a known bonus and a whole number are required",
                                     std::format("{}.{}", where, key));
                }
                *target = value.get<int>();
            }
            out.partyBonuses.emplace(profession, adds);
        }
    }
    return out;
}

std::int64_t foundGold(const HirelingRules& rules, std::span<const std::uint32_t> professions,
                       std::int64_t gold) noexcept {
    // Each in the order of the professions, on what the last made.
    for (const auto& [profession, percent] : rules.goldBonus) {
        if (std::ranges::find(professions, profession) != professions.end()) {
            gold += gold * percent / 100;
        }
    }
    return gold;
}

JourneyKind journeyKindOf(const HirelingRules& rules, std::uint32_t house) noexcept {
    return house < rules.firstBoatHouse ? JourneyKind::Stable : JourneyKind::Boat;
}

int journeyDays(const HirelingRules& rules, JourneyKind kind, int days,
                std::span<const std::uint32_t> professions) noexcept {
    const auto hired = [&](std::uint32_t profession) {
        return std::ranges::find(professions, profession) != professions.end();
    };
    if (kind == JourneyKind::Walk) {
        for (const auto& [profession, set] : rules.walkSet) {
            if (hired(profession)) {
                days = set;
            }
        }
    }
    const auto* less = &rules.boatLess;
    if (kind == JourneyKind::Walk) {
        less = &rules.walkLess;
    } else if (kind == JourneyKind::Stable) {
        less = &rules.stableLess;
    }
    for (const auto& [profession, off] : *less) {
        if (hired(profession)) {
            days -= off;
        }
    }
    return std::max(days, rules.leastDays);
}

bool act(const HirelingRules& rules, const HirelingAction& action, std::span<Character> characters,
         std::int32_t& food, const std::function<int(const Character&)>& fullHitPoints) {
    if (action.food > 0) {
        if (food >= rules.mostFood) {
            return false;
        }
        food = std::min(food + action.food, rules.mostFood);
    }
    for (auto& character : characters) {
        for (std::size_t i = 0; action.cures && i < kConditions; ++i) {
            if (std::ranges::find(action.keeps, i) == action.keeps.end()) {
                character.conditions.at(i) = 0;
            }
        }
        if (action.heals) {
            character.hitPoints = fullHitPoints(character);
        }
    }
    return true;
}

PartyBonuses partyBonuses(const HirelingRules& rules, std::span<const std::uint32_t> professions) noexcept {
    PartyBonuses out;
    for (const auto& [profession, bonus] : rules.partyBonuses) {
        if (std::ranges::find(professions, profession) != professions.end()) {
            out.weaponSkills += bonus.weaponSkills;
            out.armorSkills += bonus.armorSkills;
            out.luck += bonus.luck;
            out.elementResistances += bonus.elementResistances;
            out.perception += bonus.perception;
            out.experience += bonus.experience;
        }
    }
    return out;
}

Result<HirelingRules> loadHirelingRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseHirelingRules(text.value(), file.generic_string());
}

} // namespace mm6r::rules
