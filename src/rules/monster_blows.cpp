#include "mm6r/rules/monster_blows.h"

#include "mm6r/rules/inventory.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <format>
#include <utility>
#include <vector>

namespace mm6r::rules {

using core::makeError;
using core::Result;

Result<MonsterBlowRules> parseMonsterBlowRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    MonsterBlowRules out;
    const auto entry = root.find("monsterBlows");
    if (entry == root.end()) {
        return out;
    }
    const auto where = std::format("{}: monsterBlows", source);
    if (!entry->is_object()) {
        return makeError("an object is required", where);
    }
    const auto number = [&](const char* key, auto& into) {
        const auto found = entry->find(key);
        if (found == entry->end() || !found->is_number()) {
            return false;
        }
        into = found->get<std::remove_reference_t<decltype(into)>>();
        return true;
    };
    const auto list = [&](const char* key, auto& into) {
        const auto found = entry->find(key);
        if (found == entry->end() || !found->is_array()) {
            return false;
        }
        try {
            into = found->get<std::remove_reference_t<decltype(into)>>();
        } catch (const nlohmann::json::exception&) {
            return false;
        }
        return true;
    };
    const auto kinds = entry->find("kinds");
    if (!number("hitBase", out.hitBase) || !number("hitLevelTimes", out.hitLevelTimes) ||
        !number("hitAbove", out.hitAbove) || !number("cursedMissPercent", out.cursedMissPercent) ||
        !list("rolledObjects", out.rolledObjects) || !list("metalArmor", out.metalArmor) ||
        !list("metalSounds", out.metalSounds) || !list("fleshSounds", out.fleshSounds) ||
        !number("recoveryBase", out.recoveryBase) || !number("recoveryScale", out.recoveryScale) ||
        !number("lowHitPoints", out.lowHitPoints) || !number("reach", out.reach) ||
        !list("areaObjects", out.areaObjects) || !number("areaReach", out.areaReach) ||
        kinds == entry->end() || !kinds->is_object()) {
        return makeError(
            "hitBase, hitLevelTimes, hitAbove, cursedMissPercent, kinds, "
            "rolledObjects, metalArmor, metalSounds, fleshSounds, "
            "recoveryBase, recoveryScale, lowHitPoints, reach, areaObjects and areaReach are required",
            where);
    }
    for (const auto& [word, kind] : kinds->items()) {
        if (!kind.is_number_integer()) {
            return makeError("kinds are kinds of hurt", where);
        }
        out.kinds.emplace(word, kind.get<int>());
    }
    if (const auto preferences = entry->find("preferences"); preferences != entry->end()) {
        if (!preferences->is_array()) {
            return makeError("preferences is a list", where);
        }
        for (const auto& one : *preferences) {
            const auto letter = one.find("letter");
            if (!one.is_object() || letter == one.end() || !letter->is_string() ||
                letter->get<std::string>().size() != 1) {
                return makeError("each preference: a letter, with a line or a sex", where);
            }
            out.preferences.push_back({.letter = static_cast<char>(std::tolower(
                                           static_cast<unsigned char>(letter->get<std::string>().front()))),
                                       .line = one.value("line", -1),
                                       .sex = one.value("sex", -1)});
        }
    }
    const auto halving = entry->find("halving");
    if (halving == entry->end() || !halving->is_object()) {
        return makeError("halving is required", where);
    }
    try {
        out.halvingBuff = halving->at("buff").get<std::string>();
        out.halvingSpecials = halving->at("specials").get<std::vector<std::int32_t>>();
        out.halvingArmor = halving->at("armor").get<std::vector<std::int32_t>>();
        out.halvingHands = halving->at("hands").get<std::vector<std::int32_t>>();
    } catch (const nlohmann::json::exception&) {
        return makeError("halving: buff, specials, armor and hands are required", where);
    }
    const auto specials = entry->find("specials");
    if (specials == entry->end() || !specials->is_object()) {
        return makeError("specials is required", where);
    }
    static constexpr std::array<std::string_view, 5> kResistances{"fire", "cold", "electricity", "poison",
                                                                  "magic"};
    try {
        out.specialRoll = specials->at("roll").get<int>();
        out.specialItemsBelow = specials->at("itemsBelow").get<std::int32_t>();
        out.itemTimes = specials->at("itemTimes").get<int>();
        out.materials = specials->at("materials").get<std::map<std::string, int, std::less<>>>();
        out.shieldStats = specials->at("shieldStats").get<std::vector<std::string>>();
        out.weaponStats = specials->at("weaponStats").get<std::vector<std::string>>();
        for (const auto& one : specials->at("kinds")) {
            MonsterBlowRules::Special special;
            special.word = one.at("word").get<std::string>();
            special.resist = one.at("resist").get<std::string>();
            special.condition = one.value("condition", -1);
            special.zeroHitPoints = one.value("zeroHitPoints", false);
            special.zeroSpellPoints = one.value("zeroSpellPoints", false);
            special.breaks = one.value("breaks", std::string());
            special.steals = one.value("steals", false);
            special.ages = one.value("ages", 0);
            special.drained = one.value("drained", false);
            special.specials = one.value("specials", std::vector<std::int32_t>{});
            special.items = one.value("items", std::vector<std::int32_t>{});
            special.reaction = one.value("reaction", -1);
            special.sound = one.value("sound", 0U);
            special.spark = one.value("spark", std::string());
            special.keptSpark = one.value("keptSpark", std::string());
            const bool known = special.resist == "item" || statisticOf(special.resist).has_value() ||
                               std::ranges::find(kResistances, special.resist) != kResistances.end();
            if (!known || (!special.breaks.empty() && special.breaks != "any" && special.breaks != "armor" &&
                           special.breaks != "weapon")) {
                return makeError(std::format("specials: {} resists by nothing known or breaks nothing known",
                                             special.word),
                                 where);
            }
            out.specials.push_back(std::move(special));
        }
    } catch (const nlohmann::json::exception&) {
        return makeError("specials: roll, itemsBelow, itemTimes, materials, shieldStats, weaponStats and "
                         "kinds (each a word and a resist) are required",
                         where);
    }
    // "spells": {"lays": {"<spell>": "<word>"}, "slays", "dispelResist", "dispelSpark"}.
    if (const auto spells = entry->find("spells"); spells != entry->end()) {
        try {
            for (const auto& [spell, word] : spells->at("lays").items()) {
                out.spellLays.emplace(std::stoi(spell), word.get<std::string>());
            }
            out.spellSlays = spells->at("slays").get<std::string>();
            out.dispelResist = spells->at("dispelResist").get<std::string>();
            out.dispelSpark = spells->at("dispelSpark").get<std::string>();
        } catch (const std::exception&) {
            return makeError("spells: lays, slays, dispelResist and dispelSpark are required", where);
        }
        const auto known = [&out](const std::string& word) { return specialNamed(out, word) != nullptr; };
        if (!known(out.spellSlays) ||
            !std::ranges::all_of(out.spellLays, [&](const auto& one) { return known(one.second); })) {
            return makeError("spells: each word is one of the specials", where);
        }
    }
    return out;
}

namespace {

std::string lower(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    return out;
}

bool contains(const std::vector<std::string>& words, std::string_view word) {
    const auto wanted = lower(word);
    return std::ranges::any_of(words, [&](const std::string& one) { return lower(one) == wanted; });
}

bool whole(const CharacterItem* item) {
    return item != nullptr && item->number != 0 && (item->flags & kBroken) == 0;
}

int roll(int count, int sides, const Random& random) {
    int total = 0;
    for (int i = 0; i < count && sides > 0; ++i) {
        total += static_cast<int>(random(static_cast<std::size_t>(sides))) + 1;
    }
    return total;
}

} // namespace

bool monsterHits(const MonsterBlowRules& rules, int armorClass, int level, const Random& random) {
    const int spread = std::max(1, armorClass + (rules.hitLevelTimes * level) + rules.hitBase);
    return static_cast<int>(random(static_cast<std::size_t>(spread))) + 1 > armorClass + rules.hitAbove;
}

int monsterDamage(const CastingRules& casting, const data::MonsterKind& kind, MonsterAttack attack, int spell,
                  int hitPoints, const Random& random) {
    switch (attack) {
    case MonsterAttack::First:
        return roll(kind.attack.damage.count, kind.attack.damage.sides, random) + kind.attack.damage.bonus;
    case MonsterAttack::Second:
        return roll(kind.secondAttack.damage.count, kind.secondAttack.damage.sides, random) +
               kind.secondAttack.damage.bonus;
    case MonsterAttack::Spell:
        break;
    }
    return spellDamage(casting, spell, kind.spellSkill, hitPoints, random);
}

int monsterDamageKind(const MonsterBlowRules& rules, const CastingRules& casting,
                      const data::MonsterKind& kind, MonsterAttack attack, std::string_view spellKind) {
    if (attack == MonsterAttack::Spell) {
        return spellHarmKind(casting, spellKind);
    }
    std::string word = attack == MonsterAttack::First ? kind.attack.type : kind.secondAttack.type;
    std::ranges::transform(word, word.begin(), [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    int found = -1;
    std::size_t longest = 0;
    for (const auto& [start, hurt] : rules.kinds) {
        if (start.size() > longest && word.starts_with(start)) {
            found = hurt;
            longest = start.size();
        }
    }
    return found;
}

std::vector<std::size_t> monsterTargets(const HarmRules& harm, const MonsterBlowRules& rules,
                                        std::string_view preference, std::span<const Character> characters,
                                        bool everyone, const Random& random) {
    const auto in = [](const Character& character, std::size_t condition) {
        return condition < character.conditions.size() && character.conditions.at(condition) != 0;
    };
    std::vector<std::size_t> out;
    for (std::size_t n = 0; n < characters.size(); ++n) {
        const auto& one = characters[n];
        const bool gone = in(one, harm.dead) || in(one, harm.stoned) || in(one, harm.eradicated);
        const bool kept = std::ranges::any_of(
            harm.out, [&](std::size_t condition) { return condition != harm.asleep && in(one, condition); });
        if (everyone ? !gone : !kept) {
            out.push_back(n);
        }
    }
    if (everyone || characters.empty()) {
        return out;
    }
    const auto has = [preference](char letter) {
        return std::ranges::any_of(
            preference, [letter](char c) { return std::tolower(static_cast<unsigned char>(c)) == letter; });
    };
    for (const auto& liked : rules.preferences) {
        if (!has(liked.letter)) {
            continue;
        }
        std::vector<std::size_t> those;
        for (const auto n : out) {
            const auto& one = characters[n];
            if ((liked.line >= 0 && std::cmp_equal(one.classLine, liked.line)) ||
                (liked.sex >= 0 && std::cmp_equal(one.sex, liked.sex))) {
                those.push_back(n);
            }
        }
        if (!those.empty()) {
            return {those.at(random(those.size()))};
        }
    }
    return {out.empty() ? 0 : out.at(random(out.size()))};
}

std::uint32_t blowSound(const MonsterBlowRules& rules, const data::Item* armor, const Random& random) {
    const bool metal =
        armor != nullptr && std::ranges::any_of(rules.metalArmor, [&](const std::string& skill) {
            return std::ranges::equal(armor->skillGroup, skill, [](unsigned char a, unsigned char b) {
                return std::tolower(a) == std::tolower(b);
            });
        });
    const auto& sounds = metal ? rules.metalSounds : rules.fleshSounds;
    return sounds.empty() ? 0 : sounds.at(random(sounds.size()));
}

int blowRecovery(const MonsterBlowRules& rules, int endurance) {
    return std::max(
        0, static_cast<int>(static_cast<float>(rules.recoveryBase - endurance) * rules.recoveryScale));
}

int missileHalvings(const MonsterBlowRules& rules, const CharacterRules& characterRules,
                    const Character& character) {
    int halvings = 0;
    const auto buff = characterRules.buffs.slot(rules.halvingBuff);
    if (buff && character.buffs.at(*buff).active()) {
        ++halvings;
    }
    bool special = false;
    for (std::size_t slot = 0; slot < kEquipmentSlots; ++slot) {
        const auto* item = character.equipped(static_cast<EquipmentSlot>(slot));
        special = special || (whole(item) && std::ranges::find(rules.halvingSpecials, item->special) !=
                                                 rules.halvingSpecials.end());
    }
    halvings += special ? 1 : 0;
    const auto* armor = character.equipped(EquipmentSlot::Armor);
    if (whole(armor) && std::ranges::find(rules.halvingArmor, armor->number) != rules.halvingArmor.end()) {
        ++halvings;
    }
    const auto held = [&](EquipmentSlot slot) {
        const auto* item = character.equipped(slot);
        return whole(item) && std::ranges::find(rules.halvingHands, item->number) != rules.halvingHands.end();
    };
    if (held(EquipmentSlot::MainHand) || held(EquipmentSlot::OffHand)) {
        ++halvings;
    }
    return halvings;
}

const MonsterBlowRules::Special* monsterSpecial(const MonsterBlowRules& rules,
                                                const data::MonsterKind& kind) {
    const auto cell = lower(kind.bonus);
    const auto found = std::ranges::find_if(rules.specials, [&](const MonsterBlowRules::Special& one) {
        return cell.find(one.word) != std::string::npos;
    });
    return found == rules.specials.end() ? nullptr : &*found;
}

const MonsterBlowRules::Special* specialNamed(const MonsterBlowRules& rules, std::string_view word) {
    const auto found = std::ranges::find(rules.specials, word, &MonsterBlowRules::Special::word);
    return found == rules.specials.end() ? nullptr : &*found;
}

namespace {

// Whether something kept off by `resist` and `luck` lands (read from the exe).
bool landsOver(const MonsterBlowRules& rules, int resist, int luck, const Random& random) {
    const int spread = resist + luck + rules.specialRoll;
    return spread <= rules.specialRoll ||
           std::cmp_less(random(static_cast<std::size_t>(spread)), rules.specialRoll);
}

// What keeps a special of `resist` (but "item") off.
int resistOf(std::string_view resist, const SpecialResists& resists) {
    if (const auto statistic = statisticOf(resist)) {
        return resists.statistics.at(static_cast<std::size_t>(*statistic));
    }
    static constexpr std::array<std::string_view, 5> kResistances{"fire", "cold", "electricity", "poison",
                                                                  "magic"};
    const auto at = static_cast<std::size_t>(
        std::ranges::distance(kResistances.begin(), std::ranges::find(kResistances, resist)));
    return at < kResistances.size() ? resists.resistances.at(at) : 0;
}

} // namespace

bool specialLands(const MonsterBlowRules& rules, std::string_view resist, const SpecialResists& resists,
                  const Random& random) {
    return landsOver(rules, resistOf(resist, resists), resists.luck, random);
}

SpecialStrike strikeSpecial(const MonsterBlowRules& rules, const MonsterBlowRules::Special& special,
                            const data::ItemTable& items, const SpecialResists& resists, Character& character,
                            std::int64_t now, const Random& random) {
    const auto regular = [&](const CharacterItem& item) {
        return item.number > 0 && item.number < rules.specialItemsBelow;
    };
    // The item it falls on, picked before the roll; none, nothing happens.
    std::vector<std::size_t> picks; // index of `items`, or for a theft the cell
    if (special.steals) {
        for (std::size_t cell = 0; cell < character.inventory.size(); ++cell) {
            const auto index = character.inventory.at(cell);
            if (index > 0 && std::cmp_less_equal(index, character.items.size()) &&
                regular(character.items.at(static_cast<std::size_t>(index - 1)))) {
                picks.push_back(cell);
            }
        }
    } else if (special.breaks == "any") {
        for (std::size_t i = 0; i < character.items.size(); ++i) {
            if (regular(character.items[i]) && (character.items[i].flags & kBroken) == 0) {
                picks.push_back(i);
            }
        }
    } else if (!special.breaks.empty()) {
        const bool armor = special.breaks == "armor";
        const auto add = [&](EquipmentSlot slot, const std::vector<std::string>* stats) {
            const auto index = character.equipment.at(static_cast<std::size_t>(slot));
            const auto* item = character.equipped(slot);
            const auto* kind = item != nullptr ? items.find(item->number) : nullptr;
            if (whole(item) && (stats == nullptr || (kind != nullptr && contains(*stats, kind->equipStat)))) {
                picks.push_back(static_cast<std::size_t>(index - 1));
            }
        };
        add(EquipmentSlot::OffHand, armor ? &rules.shieldStats : &rules.weaponStats);
        add(EquipmentSlot::MainHand, armor ? &rules.shieldStats : &rules.weaponStats);
        add(armor ? EquipmentSlot::Armor : EquipmentSlot::Bow, nullptr);
    }
    const bool onItem = special.steals || !special.breaks.empty();
    if (onItem && picks.empty()) {
        return {};
    }
    const std::size_t pick = onItem ? picks.at(random(picks.size())) : 0;
    int resist = 0;
    if (special.resist == "item") {
        const auto& item = character.items.at(pick);
        const auto* kind = items.find(item.number);
        if (kind != nullptr) {
            const auto material = rules.materials.find(lower(kind->material));
            resist =
                rules.itemTimes * (kind->mod2 + (material != rules.materials.end() ? material->second : 0));
        }
    } else {
        resist = resistOf(special.resist, resists);
    }
    if (!landsOver(rules, resist, resists.luck, random)) {
        return {};
    }
    // Kept off by what it wears (the exe also lets any broken item in the
    // cloak's place or a hand keep off poison and stone: an obvious bug,
    // left out).
    for (std::size_t slot = 0; slot < kEquipmentSlots; ++slot) {
        const auto* item = character.equipped(static_cast<EquipmentSlot>(slot));
        if (whole(item) && (std::ranges::find(special.specials, item->special) != special.specials.end() ||
                            std::ranges::find(special.items, item->number) != special.items.end())) {
            return {.landed = true, .spark = special.keptSpark};
        }
    }
    if (special.condition >= 0 && std::cmp_less(special.condition, character.conditions.size())) {
        auto& began = character.conditions.at(static_cast<std::size_t>(special.condition));
        if (began == 0) {
            began = now;
        }
        if (special.zeroHitPoints && character.hitPoints > 0) {
            character.hitPoints = 0;
        }
        if (special.zeroSpellPoints && character.spellPoints > 0) {
            character.spellPoints = 0;
        }
    }
    if (special.steals) {
        (void)takeFromBag(character, pick);
    } else if (!special.breaks.empty()) {
        character.items.at(pick).flags |= kBroken;
    }
    character.ageBonus += special.ages;
    if (special.drained) {
        character.spellPoints = 0;
    }
    return {.landed = true, .reaction = special.reaction, .sound = special.sound, .spark = special.spark};
}

} // namespace mm6r::rules
