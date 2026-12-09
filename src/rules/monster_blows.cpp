#include "mm6r/rules/monster_blows.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <format>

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
        !number("spellSides", out.spellSides) || !list("oneDieSpells", out.oneDieSpells) ||
        !number("spellKind", out.spellKind) || !list("rolledObjects", out.rolledObjects) ||
        !list("metalArmor", out.metalArmor) || !list("metalSounds", out.metalSounds) ||
        !list("fleshSounds", out.fleshSounds) || !number("recoveryBase", out.recoveryBase) ||
        !number("recoveryScale", out.recoveryScale) || !number("lowHitPoints", out.lowHitPoints) ||
        !number("reach", out.reach) || kinds == entry->end() || !kinds->is_object() || out.spellSides < 1) {
        return makeError("hitBase, hitLevelTimes, hitAbove, cursedMissPercent, kinds, spellSides (1 and up), "
                         "oneDieSpells, spellKind, rolledObjects, metalArmor, metalSounds, fleshSounds, "
                         "recoveryBase, recoveryScale, lowHitPoints and reach are required",
                         where);
    }
    for (const auto& [word, kind] : kinds->items()) {
        if (!kind.is_number_integer()) {
            return makeError("kinds are kinds of hurt", where);
        }
        out.kinds.emplace(word, kind.get<int>());
    }
    return out;
}

namespace {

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

int monsterDamage(const MonsterBlowRules& rules, const data::MonsterKind& kind, MonsterAttack attack,
                  int spell, const Random& random) {
    const int bonus = kind.attack.damage.bonus;
    switch (attack) {
    case MonsterAttack::First:
        return roll(kind.attack.damage.count, kind.attack.damage.sides, random) + bonus;
    case MonsterAttack::Second:
        return roll(kind.secondAttack.damage.count, kind.secondAttack.damage.sides, random) + bonus;
    case MonsterAttack::Spell:
        break;
    }
    const int count =
        std::ranges::find(rules.oneDieSpells, spell) != rules.oneDieSpells.end() ? 1 : kind.spellSkill;
    return roll(count, rules.spellSides, random) + bonus;
}

int monsterDamageKind(const MonsterBlowRules& rules, const data::MonsterKind& kind, MonsterAttack attack) {
    if (attack == MonsterAttack::Spell) {
        return rules.spellKind;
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

} // namespace mm6r::rules
