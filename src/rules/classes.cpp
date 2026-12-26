#include "mm6r/rules/classes.h"

#include <nlohmann/json.hpp>

#include <algorithm>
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

constexpr std::array<std::string_view, kStatistics> kStatisticKeys = {
    "might", "intellect", "personality", "endurance", "accuracy", "speed", "luck"};

constexpr std::array<std::pair<std::string_view, SkillAccess>, 3> kAccessKeys = {{
    {"start", SkillAccess::Start},
    {"offered", SkillAccess::Offered},
    {"learned", SkillAccess::Learned},
}};

// The place of `key` among `keys` (through `projection`); nullopt if none.
template <typename Keys, typename Key, typename Projection = std::identity>
std::optional<std::size_t> indexOf(const Keys& keys, const Key& key, Projection projection = {}) {
    std::size_t index = 0;
    for (const auto& entry : keys) {
        if (std::invoke(projection, entry) == key) {
            return index;
        }
        ++index;
    }
    return std::nullopt;
}

bool isKey(const nlohmann::json& value) {
    return value.is_string() && !value.get<std::string>().empty();
}

// Three whole numbers, at least 0, into `out`.
bool readTriple(const nlohmann::json& value, std::array<int, 3>& out) {
    if (!value.is_array() || value.size() != out.size()) {
        return false;
    }
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (!value[i].is_number_unsigned()) {
            return false;
        }
        out[i] = value[i].get<int>();
    }
    return true;
}

// `hitPoints` or `spellPoints` of a class at `where`.
Result<PointsDef> readPoints(const nlohmann::json& value, const std::string& where) {
    if (!value.is_object()) {
        return makeError("an object is required", where);
    }
    PointsDef points;
    const auto base = value.find("base");
    if (base == value.end() || !base->is_number_unsigned()) {
        return makeError("a whole number is required", where + ".base");
    }
    points.base = base->get<int>();
    const auto perLevel = value.find("perLevel");
    if (perLevel == value.end() || !readTriple(*perLevel, points.perLevel)) {
        return makeError("three whole numbers are required, one a tier", where + ".perLevel");
    }
    return points;
}

Result<std::vector<SkillDef>> readSkills(const nlohmann::json& root, std::string_view source) {
    const auto skills = root.find("skills");
    if (skills == root.end() || !skills->is_array()) {
        return makeError("an array is required", std::format("{}: skills", source));
    }
    std::vector<SkillDef> result;
    for (std::size_t i = 0; i < skills->size(); ++i) {
        const auto& entry = (*skills)[i];
        const auto where = [&](std::string_view key) {
            return std::format("{}: skills[{}].{}", source, i, key);
        };
        if (!entry.is_object()) {
            return makeError("an object is required", std::format("{}: skills[{}]", source, i));
        }
        const auto key = entry.find("key");
        if (key == entry.end() || !isKey(*key)) {
            return makeError("a key is required", where("key"));
        }
        const auto name = key->get<std::string>();
        if (std::ranges::any_of(result, [&](const SkillDef& skill) { return skill.key == name; })) {
            return makeError("the key is used twice", where("key"));
        }
        const auto index = entry.find("originalIndex");
        if (index == entry.end() || !index->is_number_unsigned() || index->get<unsigned>() == 0 ||
            index->get<unsigned>() > 0xFFFFU) {
            return makeError("a positive row of SKILLDES.TXT is required", where("originalIndex"));
        }
        SkillDef skill{.key = name,
                       .originalIndex = index->get<std::uint16_t>(),
                       .category = SkillDef::Category::Misc,
                       .nameText = 0,
                       .classPoints = {},
                       .attack = {},
                       .damage = {},
                       .armorClass = {},
                       .ignoresMight = false,
                       .shoots = false};
        if (const auto category = entry.find("category"); category != entry.end()) {
            constexpr std::array<std::pair<std::string_view, SkillDef::Category>, 4> kCategories = {{
                {"weapon", SkillDef::Category::Weapon},
                {"armor", SkillDef::Category::Armor},
                {"magic", SkillDef::Category::Magic},
                {"misc", SkillDef::Category::Misc},
            }};
            const auto categoryName = category->is_string() ? category->get<std::string>() : std::string();
            const auto found =
                indexOf(kCategories, categoryName, &std::pair<std::string_view, SkillDef::Category>::first);
            if (!found) {
                return makeError("weapon, armor, magic or misc is required", where("category"));
            }
            skill.category = kCategories.at(*found).second;
        }
        if (const auto nameText = entry.find("nameText"); nameText != entry.end()) {
            if (!nameText->is_number_unsigned()) {
                return makeError("a whole number is required", where("nameText"));
            }
            skill.nameText = nameText->get<int>();
        }
        for (const auto& [field, out] :
             {std::pair{"ignoresMight", &skill.ignoresMight}, std::pair{"shoots", &skill.shoots}}) {
            const auto value = entry.find(field);
            if (value != entry.end()) {
                if (!value->is_boolean()) {
                    return makeError("true or false is required", where(field));
                }
                *out = value->get<bool>();
            }
        }
        for (const auto& [field, out] :
             {std::pair{"attack", &skill.attack}, std::pair{"damage", &skill.damage},
              std::pair{"armorClass", &skill.armorClass}}) {
            const auto value = entry.find(field);
            if (value != entry.end() && !readTriple(*value, *out)) {
                return makeError("three whole numbers are required: Basic, Expert, Master", where(field));
            }
        }
        const auto bonus = entry.find("classPoints");
        if (bonus != entry.end()) {
            if (!bonus->is_object()) {
                return makeError("an object is required", where("classPoints"));
            }
            const auto to = bonus->find("to");
            const auto target =
                (to == bonus->end() || !to->is_string()) ? std::string() : to->get<std::string>();
            if (target == "hitPoints") {
                skill.classPoints.target = ClassPointsBonus::Target::HitPoints;
            } else if (target == "spellPoints") {
                skill.classPoints.target = ClassPointsBonus::Target::SpellPoints;
            } else {
                return makeError("hitPoints or spellPoints is required", where("classPoints.to"));
            }
            const auto byMastery = bonus->find("byMastery");
            if (byMastery == bonus->end() || !readTriple(*byMastery, skill.classPoints.byMastery)) {
                return makeError("three whole numbers are required: Basic, Expert, Master",
                                 where("classPoints.byMastery"));
            }
        }
        result.push_back(std::move(skill));
    }
    return result;
}

Result<ClassLineDef> readClass(const nlohmann::json& entry, const std::vector<SkillDef>& skills,
                               const std::string& at) {
    if (!entry.is_object()) {
        return makeError("an object is required", at);
    }
    ClassLineDef line;
    const auto key = entry.find("key");
    if (key == entry.end() || !isKey(*key)) {
        return makeError("a key is required", at + ".key");
    }
    line.key = key->get<std::string>();
    const auto tiers = entry.find("tiers");
    if (tiers == entry.end() || !tiers->is_array() || tiers->size() != line.tiers.size() ||
        !std::ranges::all_of(*tiers, isKey)) {
        return makeError("three keys are required", at + ".tiers");
    }
    for (std::size_t t = 0; t < line.tiers.size(); ++t) {
        line.tiers[t] = (*tiers)[t].get<std::string>();
    }
    for (const auto& [name, points] :
         {std::pair{"hitPoints", &line.hitPoints}, std::pair{"spellPoints", &line.spellPoints}}) {
        const auto value = entry.find(name);
        if (value == entry.end()) {
            return makeError("an object is required", std::format("{}.{}", at, name));
        }
        auto read = readPoints(*value, std::format("{}.{}", at, name));
        if (!read) {
            return read.error();
        }
        *points = read.value();
    }
    const auto spellStatistics = entry.find("spellPoints")->find("statistics");
    const auto statisticsAt = at + ".spellPoints.statistics";
    if (spellStatistics == entry.find("spellPoints")->end() || !spellStatistics->is_array()) {
        return makeError("an array of statistics is required", statisticsAt);
    }
    for (const auto& name : *spellStatistics) {
        const auto statistic = name.is_string() ? statisticOf(name.get<std::string>()) : std::nullopt;
        if (!statistic) {
            return makeError("a statistic is required (might .. luck)", statisticsAt);
        }
        line.spellStatistics.push_back(*statistic);
    }
    const auto start = entry.find("startStatistics");
    if (start == entry.end() || !start->is_object()) {
        return makeError("an object is required", at + ".startStatistics");
    }
    for (std::size_t s = 0; s < kStatistics; ++s) {
        const auto value = start->find(kStatisticKeys[s]);
        if (value == start->end() || !value->is_number_unsigned()) {
            return makeError("a whole number is required",
                             std::format("{}.startStatistics.{}", at, kStatisticKeys[s]));
        }
        line.startStatistics[s] = value->get<int>();
    }
    const auto access = entry.find("skills");
    if (access == entry.end() || !access->is_object()) {
        return makeError("an object is required", at + ".skills");
    }
    line.skills.assign(skills.size(), SkillAccess::None);
    for (const auto& [name, value] : access->items()) {
        const auto skill = std::ranges::find(skills, name, &SkillDef::key);
        const auto kind = value.is_string() ? indexOf(kAccessKeys, value.get<std::string>(),
                                                      &std::pair<std::string_view, SkillAccess>::first)
                                            : std::nullopt;
        if (skill == skills.end() || !kind) {
            return makeError("a skill with start, offered or learned is required",
                             std::format("{}.skills.{}", at, name));
        }
        line.skills[static_cast<std::size_t>(skill - skills.begin())] = kAccessKeys.at(*kind).second;
    }
    return line;
}

Result<std::vector<StatisticStep>> readEffects(const nlohmann::json& root, std::string_view source) {
    const auto where = std::format("{}: statisticEffects", source);
    const auto effects = root.find("statisticEffects");
    if (effects == root.end() || !effects->is_array() || effects->empty()) {
        return makeError("an array of [from, effect] is required", where);
    }
    std::vector<StatisticStep> result;
    for (const auto& step : *effects) {
        if (!step.is_array() || step.size() != 2 || !step[0].is_number_unsigned() ||
            !step[1].is_number_integer()) {
            return makeError("an array of [from, effect] is required", where);
        }
        const auto from = step[0].get<int>();
        if (!result.empty() && from >= result.back().from) {
            return makeError("the steps go down", where);
        }
        result.push_back({.from = from, .effect = step[1].get<int>()});
    }
    if (result.back().from != 0) {
        return makeError("the last step is from 0", where);
    }
    return result;
}

// `conditions` and `conditionPriority`; both may be absent.
Result<void> readConditions(const nlohmann::json& root, std::string_view source, CharacterRules& rules) {
    const auto conditions = root.find("conditions");
    if (conditions != root.end()) {
        if (!conditions->is_array()) {
            return makeError("an array is required", std::format("{}: conditions", source));
        }
        for (std::size_t i = 0; i < conditions->size(); ++i) {
            const auto& entry = (*conditions)[i];
            const auto at = std::format("{}: conditions[{}]", source, i);
            const auto key = entry.is_object() ? entry.find("key") : entry.end();
            if (!entry.is_object() || key == entry.end() || !isKey(*key)) {
                return makeError("an object with a key is required", at);
            }
            ConditionDef condition{.key = key->get<std::string>(), .statisticPercents = {}, .nameText = 0};
            if (const auto name = entry.find("nameText"); name != entry.end()) {
                if (!name->is_number_unsigned()) {
                    return makeError("a whole number is required", at + ".nameText");
                }
                condition.nameText = name->get<int>();
            }
            const auto percents = entry.find("statisticPercents");
            if (percents == entry.end() || !percents->is_object()) {
                return makeError("an object is required", at + ".statisticPercents");
            }
            for (std::size_t s = 0; s < kStatistics; ++s) {
                const auto value = percents->find(kStatisticKeys[s]);
                if (value == percents->end() || !value->is_number_unsigned()) {
                    return makeError("a whole number is required",
                                     std::format("{}.statisticPercents.{}", at, kStatisticKeys[s]));
                }
                condition.statisticPercents[s] = value->get<int>();
            }
            if (std::ranges::find(rules.conditions, condition.key, &ConditionDef::key) !=
                rules.conditions.end()) {
                return makeError("the key is used twice", at + ".key");
            }
            rules.conditions.push_back(std::move(condition));
        }
    }
    if (const auto good = root.find("conditionGoodText"); good != root.end()) {
        if (!good->is_number_unsigned()) {
            return makeError("a whole number is required", std::format("{}: conditionGoodText", source));
        }
        rules.goodConditionText = good->get<int>();
    }
    // Lists of conditions by their keys: their indices in `conditions`.
    for (const auto& [name, out] : {std::pair{"conditionPriority", &rules.conditionPriority},
                                    std::pair{"conditionsUnable", &rules.conditionsUnable}}) {
        const auto list = root.find(name);
        if (list == root.end()) {
            continue;
        }
        const auto where = std::format("{}: {}", source, name);
        if (!list->is_array()) {
            return makeError("an array of conditions is required", where);
        }
        for (const auto& key : *list) {
            const auto found = key.is_string() ? std::ranges::find(rules.conditions, key.get<std::string>(),
                                                                   &ConditionDef::key)
                                               : rules.conditions.end();
            if (found == rules.conditions.end()) {
                return makeError("a condition of `conditions` is required", where);
            }
            out->push_back(static_cast<std::size_t>(found - rules.conditions.begin()));
        }
    }
    return {};
}

// `characterLimits`; may be absent.
Result<void> readLimits(const nlohmann::json& root, std::string_view source, CharacterLimits& limits) {
    const auto entry = root.find("characterLimits");
    if (entry == root.end()) {
        return {};
    }
    const auto at = std::format("{}: characterLimits", source);
    if (!entry->is_object()) {
        return makeError("an object is required", at);
    }
    for (const auto& [name, out] : {std::pair{"minimumDamage", &limits.minimumDamage},
                                    std::pair{"minimumArmorClass", &limits.minimumArmorClass},
                                    std::pair{"minimumSpellPoints", &limits.minimumSpellPoints},
                                    std::pair{"minimumHitPoints", &limits.minimumHitPoints}}) {
        const auto value = entry->find(name);
        if (value == entry->end()) {
            continue;
        }
        if (!value->is_number_integer()) {
            return makeError("a whole number is required", std::format("{}.{}", at, name));
        }
        *out = value->get<int>();
    }
    const auto dice = entry->find("extraDice");
    if (dice != entry->end()) {
        if (!dice->is_object() || !dice->contains("count") || !(*dice)["count"].is_number_unsigned() ||
            !dice->contains("skill") || !(*dice)["skill"].is_string()) {
            return makeError("count and skill are required", at + ".extraDice");
        }
        limits.extraDice = (*dice)["count"].get<int>();
        limits.extraDiceSkill = (*dice)["skill"].get<std::string>();
    }
    return {};
}

// `buffs`; may be absent.
Result<void> readBuffs(const nlohmann::json& root, std::string_view source, CharacterRules& rules) {
    const auto entry = root.find("buffs");
    if (entry == root.end()) {
        return {};
    }
    const auto at = std::format("{}: buffs", source);
    const auto names = [&](std::string_view key, std::vector<std::string>& out) -> Result<void> {
        const auto list = entry->find(key);
        if (list == entry->end() || !list->is_array() ||
            !std::ranges::all_of(*list, [](const nlohmann::json& n) { return n.is_string(); })) {
            return makeError("a list of names is required", std::format("{}.{}", at, key));
        }
        out = list->get<std::vector<std::string>>();
        return {};
    };
    if (auto read = names("character", rules.buffs.character); !read) {
        return read.error();
    }
    if (auto read = names("party", rules.buffs.party); !read) {
        return read.error();
    }
    rules.buffs.hasteRecovery = entry->value("hasteRecovery", 0);
    if (const auto ends = entry->find("hasteEnds"); ends != entry->end()) {
        const auto found = ends->is_string() ? std::ranges::find(rules.conditions, ends->get<std::string>(),
                                                                 &ConditionDef::key)
                                             : rules.conditions.end();
        if (found == rules.conditions.end()) {
            return makeError("a condition is required", at + ".hasteEnds");
        }
        rules.buffs.hasteEnds = static_cast<std::size_t>(found - rules.conditions.begin());
    }
    for (const auto& [key, ofParty, into] : {std::tuple{"characterList", false, &rules.buffs.characterList},
                                             std::tuple{"partyList", true, &rules.buffs.partyList}}) {
        const auto list = entry->find(key);
        if (list == entry->end()) {
            continue;
        }
        if (!list->is_array()) {
            return makeError("a list is required", std::format("{}.{}", at, key));
        }
        for (const auto& item : *list) {
            BuffRules::Listed listed;
            const bool shaped =
                item.is_array() && item.size() == 2 && item[0].is_number_integer() && item[1].is_array();
            if (shaped) {
                listed.text = item[0].get<int>();
                for (const auto& name : item[1]) {
                    const auto slot =
                        name.is_string() ? rules.buffs.slot(name.get<std::string>(), ofParty) : std::nullopt;
                    if (!slot) {
                        return makeError("a slot is required", std::format("{}.{}", at, key));
                    }
                    listed.slots.push_back(*slot);
                }
            }
            if (!shaped || listed.slots.empty()) {
                return makeError("[text, [slots]] is required", std::format("{}.{}", at, key));
            }
            into->push_back(std::move(listed));
        }
    }
    for (const auto& [key, ofParty, into] :
         {std::tuple{"characterPictures", false, &rules.buffs.characterPictures},
          std::tuple{"partyPictures", true, &rules.buffs.partyPictures}}) {
        const auto pictures = entry->find(key);
        if (pictures == entry->end()) {
            continue;
        }
        if (!pictures->is_object()) {
            return makeError("an object is required", std::format("{}.{}", at, key));
        }
        for (const auto& [name, group] : pictures->items()) {
            if (!group.is_string() || !rules.buffs.slot(name, ofParty)) {
                return makeError("a slot and a group are required", std::format("{}.{}.{}", at, key, name));
            }
            into->emplace(name, group.get<std::string>());
        }
    }
    if (const auto marble = entry->find("onMarble"); marble != entry->end()) {
        if (!marble->is_object()) {
            return makeError("an object is required", at + ".onMarble");
        }
        for (const auto& [name, spread] : marble->items()) {
            if (!spread.is_number_integer() || !rules.buffs.slot(name, true)) {
                return makeError("a slot of the party and a spread are required", at + ".onMarble");
            }
            rules.buffs.onMarble.emplace(name, spread.get<int>());
        }
    }
    if (const auto drains = entry->find("drains"); drains != entry->end()) {
        if (!drains->is_object()) {
            return makeError("an object is required", at + ".drains");
        }
        for (const auto& [name, minutes] : drains->items()) {
            if (!minutes.is_number_integer() || minutes.get<int>() <= 0 || !rules.buffs.slot(name, true)) {
                return makeError("a slot of the party and minutes above 0 are required", at + ".drains");
            }
            rules.buffs.drainMinutes.emplace(name, minutes.get<int>());
        }
    }
    if (const auto eye = entry->find("wizardEye"); eye != entry->end()) {
        const auto mastery = [&](std::string_view key, int& into) -> Result<void> {
            const auto value = eye->find(key);
            if (value == eye->end() || !value->is_number_integer() || value->get<int>() < 1 ||
                value->get<int>() > 3) {
                return makeError("a mastery 1 to 3 is required", std::format("{}.wizardEye.{}", at, key));
            }
            into = value->get<int>();
            return {};
        };
        if (!eye->is_object()) {
            return makeError("an object is required", at + ".wizardEye");
        }
        if (auto read = mastery("objects", rules.buffs.wizardEyeObjects); !read) {
            return read;
        }
        if (auto read = mastery("events", rules.buffs.wizardEyeEvents); !read) {
            return read;
        }
    }
    if (const auto percent = entry->find("guardianPercent"); percent != entry->end()) {
        if (!percent->is_array() || percent->size() != 3 ||
            !std::ranges::all_of(*percent, [](const nlohmann::json& p) { return p.is_number_integer(); })) {
            return makeError("three percents are required", at + ".guardianPercent");
        }
        for (std::size_t m = 0; m < 3; ++m) {
            rules.buffs.guardianPercent.at(m) = (*percent)[m].get<int>();
        }
    }
    return {};
}

// `characterAge`; may be absent.
Result<void> readAge(const nlohmann::json& root, std::string_view source, AgeEffects& age) {
    const auto entry = root.find("characterAge");
    if (entry == root.end()) {
        return {};
    }
    const auto at = std::format("{}: characterAge", source);
    if (!entry->is_object() || !entry->contains("bands") || !(*entry)["bands"].is_array() ||
        !entry->contains("percents") || !(*entry)["percents"].is_object()) {
        return makeError("bands and percents are required", at);
    }
    for (const auto& band : (*entry)["bands"]) {
        if (!band.is_number_integer()) {
            return makeError("whole numbers are required", at + ".bands");
        }
        age.bands.push_back(band.get<int>());
    }
    for (const auto& [key, list] : (*entry)["percents"].items()) {
        const auto statistic = statisticOf(key);
        if (!statistic || !list.is_array() || list.size() != age.bands.size() + 1 ||
            !std::ranges::all_of(list, [](const nlohmann::json& p) { return p.is_number_integer(); })) {
            return makeError("a statistic and a percent a band, and one past the last, are required",
                             std::format("{}.percents.{}", at, key));
        }
        age.percents.at(static_cast<std::size_t>(*statistic)) = list.get<std::vector<int>>();
    }
    return {};
}

// The target of an item effect named `key`: a statistic, a resistance or
// one of the points; nullopt if none.
std::optional<ItemEffect> itemEffectOf(std::string_view key) {
    using Target = ItemEffect::Target;
    if (const auto found = indexOf(kStatisticKeys, key)) {
        return ItemEffect{.target = Target::Statistic, .index = *found};
    }
    // As in saves.
    constexpr std::array<std::string_view, 5> kResistances = {"fire", "cold", "electricity", "poison",
                                                              "magic"};
    if (const auto found = indexOf(kResistances, key)) {
        return ItemEffect{.target = Target::Resistance, .index = *found};
    }
    constexpr std::array<std::pair<std::string_view, Target>, 4> kPoints = {
        {{"hitPoints", Target::HitPoints},
         {"spellPoints", Target::SpellPoints},
         {"armorClass", Target::ArmorClass},
         {"level", Target::Level}}};
    for (const auto& [name, target] : kPoints) {
        if (name == key) {
            return ItemEffect{.target = target};
        }
    }
    return std::nullopt;
}

// `itemBonuses`; may be absent.
Result<void> readItemBonuses(const nlohmann::json& root, std::string_view source, ItemBonusRules& bonuses) {
    const auto entry = root.find("itemBonuses");
    if (entry == root.end()) {
        return {};
    }
    const auto at = std::format("{}: itemBonuses", source);
    if (!entry->is_object()) {
        return makeError("an object is required", at);
    }
    if (const auto standard = entry->find("standard"); standard != entry->end()) {
        if (!standard->is_array()) {
            return makeError("an array is required", at + ".standard");
        }
        for (std::size_t i = 0; i < standard->size(); ++i) {
            const auto& key = (*standard)[i];
            const auto effect = key.is_string() ? itemEffectOf(key.get<std::string>()) : std::nullopt;
            if (!effect) {
                return makeError("a statistic, a resistance or points are required",
                                 std::format("{}.standard[{}]", at, i));
            }
            bonuses.standard.push_back(*effect);
        }
    }
    // An object of effects ({"might": 10}) into `out`.
    const auto effectsOf = [](const nlohmann::json& effects, const std::string& where,
                              std::vector<ItemEffect>& out) -> Result<void> {
        if (!effects.is_object()) {
            return makeError("an object is required", where);
        }
        for (const auto& [key, amount] : effects.items()) {
            auto effect = itemEffectOf(key);
            if (!effect || !amount.is_number_integer()) {
                return makeError("a statistic, a resistance or points with a whole number are required",
                                 std::format("{}.{}", where, key));
            }
            effect->amount = amount.get<int>();
            out.push_back(*effect);
        }
        return {};
    };
    for (const char* part : {"special", "artifacts"}) {
        const auto rows = entry->find(part);
        if (rows == entry->end()) {
            continue;
        }
        if (!rows->is_object()) {
            return makeError("an object is required", std::format("{}.{}", at, part));
        }
        for (const auto& [row, effects] : rows->items()) {
            const auto where = std::format("{}.{}.{}", at, part, row);
            std::size_t number = 0;
            const auto [end, error] = std::from_chars(row.data(), row.data() + row.size(), number);
            if (error != std::errc{} || end != row.data() + row.size() || number == 0) {
                return makeError("a number from 1 is required", where);
            }
            std::vector<ItemEffect> list;
            if (auto read = effectsOf(effects, where, list); !read) {
                return read.error();
            }
            if (std::string_view(part) == "special") {
                if (bonuses.special.size() < number) {
                    bonuses.special.resize(number);
                }
                bonuses.special[number - 1] = std::move(list);
            } else {
                bonuses.artifacts[static_cast<int>(number)] = std::move(list);
            }
        }
    }
    return {};
}

int sumOfPoints(const PointsDef& points, int tier, int level, int effect) {
    return points.base + (points.perLevel.at(static_cast<std::size_t>(tier)) * (level + effect));
}

} // namespace

int CharacterRules::effectOf(int value) const noexcept {
    const auto step = std::ranges::find_if(effects, [&](const StatisticStep& s) { return value >= s.from; });
    if (step != effects.end()) {
        return step->effect;
    }
    return effects.empty() ? 0 : effects.back().effect;
}

std::pair<int, std::optional<int>> CharacterRules::effectRange(int value) const noexcept {
    if (effects.empty()) {
        return {value, value};
    }
    // The steps go down from the highest; the first one reached holds the value.
    auto step = std::ranges::find_if(effects, [&](const StatisticStep& s) { return value >= s.from; });
    if (step == effects.end()) {
        step = std::prev(effects.end());
    }
    if (step == effects.begin()) {
        return {step->from, std::nullopt};
    }
    return {std::min(step->from, value), std::prev(step)->from - 1};
}

const ClassLineDef* CharacterRules::findClass(std::string_view key) const noexcept {
    const auto found = std::ranges::find(classes, key, &ClassLineDef::key);
    return found == classes.end() ? nullptr : &*found;
}

int CharacterRules::skillIndex(std::string_view key) const noexcept {
    const auto found = std::ranges::find(skills, key, &SkillDef::key);
    return found == skills.end() ? -1 : static_cast<int>(found - skills.begin());
}

SkillAccess CharacterRules::access(const ClassLineDef& line, std::string_view skill) const noexcept {
    const auto index = skillIndex(skill);
    if (index < 0 || static_cast<std::size_t>(index) >= line.skills.size()) {
        return SkillAccess::None;
    }
    return line.skills[static_cast<std::size_t>(index)];
}

int CharacterRules::skillPoints(const PointsDef& points, ClassPointsBonus::Target target, int tier,
                                std::span<const SkillLevel> known) const {
    const auto perLevel = points.perLevel.at(static_cast<std::size_t>(tier));
    int sum = 0;
    for (std::size_t i = 0; i < known.size() && i < skills.size(); ++i) {
        const auto& bonus = skills[i].classPoints;
        if (bonus.target != target || known[i].mastery == Mastery::None) {
            continue;
        }
        const auto rank = static_cast<std::size_t>(known[i].mastery) - 1;
        sum += known[i].level * perLevel * bonus.byMastery.at(rank);
    }
    return sum;
}

int CharacterRules::hitPoints(const ClassLineDef& line, int tier, int level, const Statistics& statistics,
                              std::span<const SkillLevel> known) const {
    const auto endurance = statistics[static_cast<std::size_t>(Statistic::Endurance)];
    return sumOfPoints(line.hitPoints, tier, level, effectOf(endurance)) +
           skillPoints(line.hitPoints, ClassPointsBonus::Target::HitPoints, tier, known);
}

int CharacterRules::spellPoints(const ClassLineDef& line, int tier, int level, const Statistics& statistics,
                                std::span<const SkillLevel> known) const {
    int effect = 0;
    for (const auto statistic : line.spellStatistics) {
        effect += effectOf(statistics[static_cast<std::size_t>(statistic)]);
    }
    return sumOfPoints(line.spellPoints, tier, level, effect) +
           skillPoints(line.spellPoints, ClassPointsBonus::Target::SpellPoints, tier, known);
}

int AgeEffects::percentOf(Statistic statistic, int age) const noexcept {
    const auto& byBand = percents.at(static_cast<std::size_t>(statistic));
    if (byBand.empty()) {
        return 100;
    }
    std::size_t band = 0;
    while (band < bands.size() && age >= bands[band]) {
        ++band;
    }
    return byBand.at(std::min(band, byBand.size() - 1));
}

std::optional<std::size_t> CharacterRules::mainCondition(std::span<const bool> active) const {
    for (const auto index : conditionPriority) {
        if (index < active.size() && active[index]) {
            return index;
        }
    }
    return std::nullopt;
}

bool CharacterRules::canAct(std::span<const bool> active) const {
    return std::ranges::none_of(conditionsUnable,
                                [&](std::size_t index) { return index < active.size() && active[index]; });
}

Result<CharacterRules> parseCharacterRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    CharacterRules rules;
    auto skills = readSkills(root, source);
    if (!skills) {
        return skills.error();
    }
    rules.skills = std::move(skills).value();
    const auto most = root.find("maxSkillLevel");
    if (most == root.end() || !most->is_number_integer() || most->get<int>() < 1) {
        return makeError("a whole number from 1 is required", std::format("{}: maxSkillLevel", source));
    }
    rules.maxSkillLevel = most->get<int>();
    const auto classes = root.find("classes");
    if (classes == root.end() || !classes->is_array()) {
        return makeError("an array is required", std::format("{}: classes", source));
    }
    for (std::size_t i = 0; i < classes->size(); ++i) {
        const auto at = std::format("{}: classes[{}]", source, i);
        auto line = readClass((*classes)[i], rules.skills, at);
        if (!line) {
            return line.error();
        }
        if (rules.findClass(line.value().key) != nullptr) {
            return makeError("the key is used twice", at + ".key");
        }
        rules.classes.push_back(std::move(line).value());
    }
    auto effects = readEffects(root, source);
    if (!effects) {
        return effects.error();
    }
    rules.effects = std::move(effects).value();
    if (auto read = readConditions(root, source, rules); !read) {
        return read.error();
    }
    if (auto read = readLimits(root, source, rules.limits); !read) {
        return read.error();
    }
    if (auto aged = readAge(root, source, rules.age); !aged) {
        return aged.error();
    }
    if (auto read = readItemBonuses(root, source, rules.itemBonuses); !read) {
        return read.error();
    }
    if (auto read = readBuffs(root, source, rules); !read) {
        return read.error();
    }
    return rules;
}

Result<CharacterRules> loadCharacterRules(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    return parseCharacterRules(text.value(), file.generic_string());
}

std::optional<std::size_t> BuffRules::slot(std::string_view name, bool ofParty) const {
    const auto& names = ofParty ? party : character;
    const auto found = std::ranges::find(names, name);
    if (found == names.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(found - names.begin());
}

std::optional<Statistic> statisticOf(std::string_view key) {
    const auto index = indexOf(kStatisticKeys, key);
    if (!index) {
        return std::nullopt;
    }
    return static_cast<Statistic>(*index);
}

std::string_view statisticKey(Statistic statistic) noexcept {
    const auto index = static_cast<std::size_t>(statistic);
    return index < kStatisticKeys.size() ? kStatisticKeys[index] : std::string_view{};
}

} // namespace mm6r::rules
