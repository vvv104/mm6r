#include "mm6r/rules/character.h"

#include "mm6r/data/item_table.h"
#include "mm6r/data/party_save.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <format>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

// How an item of ITEMS.TXT is used, by its equip stat (03).
enum class ItemUse : std::uint8_t { Other, Melee, MeleeOneOrTwoHands, Missile, Worn };

bool equalsIgnoringCase(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) {
            return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        };
        return lower(x) == lower(y);
    });
}

ItemUse useOf(const data::Item& item) {
    const std::string_view stat = item.equipStat;
    if (equalsIgnoringCase(stat, "Weapon") || equalsIgnoringCase(stat, "Weapon2")) {
        return ItemUse::Melee;
    }
    if (equalsIgnoringCase(stat, "Weapon1or2")) {
        return ItemUse::MeleeOneOrTwoHands;
    }
    if (equalsIgnoringCase(stat, "Missile")) {
        return ItemUse::Missile;
    }
    // What adds its numbers to the armor class (read from the exe: rings and amulets too).
    for (const std::string_view worn :
         {"Armor", "Shield", "Helm", "Belt", "Cloak", "Gauntlets", "Boots", "Ring", "Amulet"}) {
        if (equalsIgnoringCase(stat, worn)) {
            return ItemUse::Worn;
        }
    }
    return ItemUse::Other;
}

int parseNumber(std::string_view text) {
    int value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value);
    return value;
}

// The dice of a weapon: "3d3".
struct Dice {
    int count = 0;
    int sides = 0;
};

Dice diceOf(std::string_view mod1) {
    const auto d = mod1.find_first_of("dD");
    if (d == std::string_view::npos) {
        return {};
    }
    return {.count = parseNumber(mod1.substr(0, d)), .sides = parseNumber(mod1.substr(d + 1))};
}

// The skill of an item (its skill group as a key of the rules), or nullptr.
const SkillDef* skillOf(const CharacterRules& rules, const data::Item& item) {
    std::string key;
    for (const char c : item.skillGroup) {
        key += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    const auto index = rules.skillIndex(key);
    return index < 0 ? nullptr : &rules.skills[static_cast<std::size_t>(index)];
}

// What `perMastery` of `skill` gives the character at its level and mastery.
int skillBonus(const CharacterRules& rules, const Character& character, const SkillDef* skill,
               std::array<int, 3> SkillDef::* perMastery, int extraLevel = 0) {
    if (skill == nullptr) {
        return 0;
    }
    const auto index = static_cast<std::size_t>(skill - rules.skills.data());
    if (index >= character.skills.size()) {
        return 0;
    }
    const auto& known = character.skills[index];
    if (known.mastery == Mastery::None) {
        return 0;
    }
    return (known.level + extraLevel) * (skill->*perMastery).at(static_cast<std::size_t>(known.mastery) - 1);
}

// The level a skill counts at, with what the party adds; 0 if not known.
int skillLevel(const CharacterRules& rules, const Character& character, const SkillDef* skill,
               int extraLevel = 0) {
    if (skill == nullptr) {
        return 0;
    }
    const auto index = static_cast<std::size_t>(skill - rules.skills.data());
    if (index >= character.skills.size() || character.skills[index].mastery == Mastery::None) {
        return 0;
    }
    return character.skills[index].level + extraLevel;
}

int atLeast(const std::optional<int>& minimum, int value) {
    return minimum ? std::max(*minimum, value) : value;
}

DamageRange bounded(const CharacterRules& rules, DamageRange range) {
    return {.minimum = atLeast(rules.limits.minimumDamage, range.minimum),
            .maximum = atLeast(rules.limits.minimumDamage, range.maximum)};
}

// The item worn in `slot` and its kind in the table, if both exist.
struct Worn {
    const CharacterItem* item = nullptr;
    const data::Item* kind = nullptr;
};

Worn wornIn(const data::ItemTable& items, const Character& character, EquipmentSlot slot) {
    const auto* item = character.equipped(slot);
    if (item == nullptr || (item->flags & kBroken) != 0) {
        return {};
    }
    const auto* kind = items.find(item->number);
    return kind == nullptr ? Worn{} : Worn{.item = item, .kind = kind};
}

bool bears(const CombatRules::Bearers& bearers, const CharacterItem& item) {
    return bearers.items.contains(item.number) || bearers.specials.contains(item.special);
}

// How many times its damage `item` does to a monster of kind `against`.
int slayTimes(const CombatRules& combat, const CharacterItem& item, int against) {
    const auto slays = [against](const auto& kinds, int number) {
        const auto found = kinds.find(number);
        return found != kinds.end() && against >= found->second.first && against <= found->second.last;
    };
    return slays(combat.slayItems, item.number) || slays(combat.slaySpecials, item.special) ? combat.slayTimes
                                                                                            : 1;
}

// What the bonuses of the worn items add together.
struct ItemBonuses {
    Statistics statistics{};
    std::array<int, 5> resistances{};
    int hitPoints = 0;
    int spellPoints = 0;
    int armorClass = 0;
    int level = 0;

    void add(const ItemEffect& effect, int amount) {
        switch (effect.target) {
        case ItemEffect::Target::Statistic:
            statistics.at(effect.index) += amount;
            break;
        case ItemEffect::Target::Resistance:
            resistances.at(effect.index) += amount;
            break;
        case ItemEffect::Target::HitPoints:
            hitPoints += amount;
            break;
        case ItemEffect::Target::SpellPoints:
            spellPoints += amount;
            break;
        case ItemEffect::Target::ArmorClass:
            armorClass += amount;
            break;
        case ItemEffect::Target::Level:
            level += amount;
            break;
        }
    }
};

// What the item worn in `slot` adds; nothing of one broken.
ItemBonuses slotBonuses(const ItemBonusRules& rules, const Character& character, EquipmentSlot slot) {
    ItemBonuses out;
    const auto* item = character.equipped(slot);
    if (item == nullptr || (item->flags & kBroken) != 0) {
        return out;
    }
    if (const auto artifact = rules.artifacts.find(item->number); artifact != rules.artifacts.end()) {
        for (const auto& effect : artifact->second) {
            out.add(effect, effect.amount);
        }
        return out;
    }
    if (item->bonus > 0 && static_cast<std::size_t>(item->bonus) <= rules.standard.size()) {
        out.add(rules.standard[static_cast<std::size_t>(item->bonus) - 1], item->bonusStrength);
    }
    if (item->special > 0 && static_cast<std::size_t>(item->special) <= rules.special.size()) {
        for (const auto& effect : rules.special[static_cast<std::size_t>(item->special) - 1]) {
            out.add(effect, effect.amount);
        }
    }
    return out;
}

ItemBonuses bonusesOf(const ItemBonusRules& rules, const Character& character) {
    ItemBonuses out;
    for (std::size_t slot = 0; slot < kEquipmentSlots; ++slot) {
        const auto one = slotBonuses(rules, character, static_cast<EquipmentSlot>(slot));
        for (std::size_t s = 0; s < kStatistics; ++s) {
            out.statistics.at(s) += one.statistics.at(s);
        }
        for (std::size_t r = 0; r < out.resistances.size(); ++r) {
            out.resistances.at(r) += one.resistances.at(r);
        }
        out.hitPoints += one.hitPoints;
        out.spellPoints += one.spellPoints;
        out.armorClass += one.armorClass;
        out.level += one.level;
    }
    return out;
}

// The dice and bonus of the weapon held in the other hand (read from the
// exe, 0x483469: a weapon of its ITEMS.TXT, not broken); nullopt for none or
// a shield.
std::optional<DamageRange> leftHandDamage(const data::ItemTable& items, const Character& character) {
    const auto weapon = wornIn(items, character, EquipmentSlot::OffHand);
    if (weapon.kind == nullptr) {
        return std::nullopt;
    }
    const auto use = useOf(*weapon.kind);
    if (use != ItemUse::Melee && use != ItemUse::MeleeOneOrTwoHands) {
        return std::nullopt;
    }
    const auto dice = diceOf(weapon.kind->mod1);
    return DamageRange{.minimum = dice.count + weapon.kind->mod2,
                       .maximum = (dice.count * dice.sides) + weapon.kind->mod2};
}

// The resistances to the four elements come first (fire, cold,
// electricity, poison), magic after them.
constexpr std::size_t kElements = 4;

} // namespace

const CharacterItem* Character::equipped(EquipmentSlot slot) const noexcept {
    const auto index = equipment[static_cast<std::size_t>(slot)];
    if (index <= 0 || static_cast<std::size_t>(index) > items.size()) {
        return nullptr;
    }
    const auto& item = items[static_cast<std::size_t>(index) - 1];
    return item.number == 0 ? nullptr : &item;
}

EffectSummary collectEffects(const CharacterRules& rules, const data::ItemTable& items,
                             const Character& character, int year, const PartyBonuses& party) {
    EffectSummary out;
    std::array<bool, kConditions> active{};
    for (std::size_t i = 0; i < kConditions; ++i) {
        active[i] = character.conditions[i] != 0;
    }
    out.condition = rules.mainCondition(active);
    const ConditionDef* condition = (out.condition && *out.condition < rules.conditions.size())
                                        ? &rules.conditions[*out.condition]
                                        : nullptr;
    // The bonuses of worn items add to both columns, after the condition (measured).
    const auto bonuses = bonusesOf(rules.itemBonuses, character);
    // As now: the base by the percent of the age, then of the condition,
    // each rounded down, then the bonuses (read from the exe).
    const int years = age(character, year);
    for (std::size_t s = 0; s < kStatistics; ++s) {
        const auto base = character.statistics[s];
        const auto percent = condition != nullptr ? condition->statisticPercents[s] : 100;
        const auto aged = base * rules.age.percentOf(static_cast<Statistic>(s), years) / 100;
        out.baseStatistics[s] = base + bonuses.statistics[s];
        out.statistics[s] = (aged * percent / 100) + character.statisticBonuses[s] + bonuses.statistics[s];
    }
    out.statistics[static_cast<std::size_t>(Statistic::Luck)] += party.luck;
    // The spells on it, as now (read from the exe).
    for (std::size_t s = 0; s < kStatistics; ++s) {
        out.statistics[s] += buffPower(rules, character, statisticKey(static_cast<Statistic>(s)));
    }
    const auto effect = [&](Statistic s) {
        return rules.effectOf(out.statistics[static_cast<std::size_t>(s)]);
    };

    out.baseLevel = character.level + bonuses.level;
    out.level = character.level + character.levelBonus + bonuses.level;
    if (character.classLine < rules.classes.size()) {
        const auto& line = rules.classes[character.classLine];
        out.fullHitPoints =
            atLeast(rules.limits.minimumHitPoints,
                    rules.hitPoints(line, character.tier, out.level, out.statistics, character.skills) +
                        bonuses.hitPoints);
        // A class without spell points gets none from items either; the
        // bound comes after them (read from the exe).
        out.fullSpellPoints = line.spellStatistics.empty()
                                  ? 0
                                  : atLeast(rules.limits.minimumSpellPoints,
                                            rules.spellPoints(line, character.tier, out.level, out.statistics,
                                                              character.skills) +
                                                bonuses.spellPoints);
    }

    // Melee: the weapon in the main hand, or none, and the other hand's
    // dice and bonus (read from the exe, 0x483409 and 0x4834c7).
    const auto weapon = wornIn(items, character, EquipmentSlot::MainHand);
    const auto weaponUse = weapon.kind != nullptr ? useOf(*weapon.kind) : ItemUse::Other;
    const bool armed = weaponUse == ItemUse::Melee || weaponUse == ItemUse::MeleeOneOrTwoHands;
    const auto* weaponSkill = armed ? skillOf(rules, *weapon.kind) : nullptr;
    out.attack = effect(Statistic::Accuracy);
    if (armed) {
        out.attack += skillBonus(rules, character, weaponSkill, &SkillDef::attack, party.weaponSkills) +
                      weapon.kind->mod2;
        auto dice = diceOf(weapon.kind->mod1);
        if (weaponSkill != nullptr && weaponSkill->key == rules.limits.extraDiceSkill &&
            character.equipped(EquipmentSlot::OffHand) == nullptr) {
            dice.count += rules.limits.extraDice;
        }
        const auto add =
            weapon.kind->mod2 +
            skillBonus(rules, character, weaponSkill, &SkillDef::damage, party.weaponSkills) +
            ((weaponSkill != nullptr && weaponSkill->ignoresMight) ? 0 : effect(Statistic::Might));
        out.damage =
            bounded(rules, {.minimum = dice.count + add, .maximum = (dice.count * dice.sides) + add});
    } else {
        const auto might = effect(Statistic::Might);
        out.damage = bounded(rules, {.minimum = might, .maximum = might});
    }
    if (const auto left = leftHandDamage(items, character)) {
        out.damage = bounded(rules, {.minimum = out.damage.minimum + left->minimum,
                                     .maximum = out.damage.maximum + left->maximum});
    }
    // Bless to the attack (hand to hand and with missiles), Heroism to the
    // damage hand to hand (read from the exe).
    const int blessed = buffPower(rules, character, "attack");
    out.attack += blessed;
    const int heroic = buffPower(rules, character, "damage");
    out.damage =
        bounded(rules, {.minimum = out.damage.minimum + heroic, .maximum = out.damage.maximum + heroic});

    // Shooting: a weapon in hand that shoots, else the bow.
    out.shoot = effect(Statistic::Accuracy);
    if (weaponSkill != nullptr && weaponSkill->shoots) {
        out.shoot = out.attack;
        out.shootDamage = out.damage;
    } else if (const auto bow = wornIn(items, character, EquipmentSlot::Bow);
               bow.kind != nullptr && useOf(*bow.kind) == ItemUse::Missile) {
        const auto* bowSkill = skillOf(rules, *bow.kind);
        out.shoot +=
            skillBonus(rules, character, bowSkill, &SkillDef::attack, party.weaponSkills) + bow.kind->mod2;
        const auto dice = diceOf(bow.kind->mod1);
        const auto add = bow.kind->mod2 +
                         skillBonus(rules, character, bowSkill, &SkillDef::damage, party.weaponSkills) +
                         ((bowSkill != nullptr && bowSkill->ignoresMight) ? 0 : effect(Statistic::Might));
        out.shootDamage =
            bounded(rules, {.minimum = dice.count + add, .maximum = (dice.count * dice.sides) + add});
    }

    out.shoot += blessed;

    // Armor class: what is worn, the skills of what is worn and of the weapon in hand, and Speed.
    int armorClass = effect(Statistic::Speed) + bonuses.armorClass;
    for (std::size_t slot = 0; slot < kEquipmentSlots; ++slot) {
        const auto worn = wornIn(items, character, static_cast<EquipmentSlot>(slot));
        if (worn.kind == nullptr) {
            continue;
        }
        const auto use = useOf(*worn.kind);
        if (use == ItemUse::Worn) {
            armorClass += parseNumber(worn.kind->mod1) + worn.kind->mod2;
        }
        const bool inHand = static_cast<EquipmentSlot>(slot) == EquipmentSlot::MainHand;
        if (use == ItemUse::Worn || (inHand && armed)) {
            armorClass += skillBonus(rules, character, skillOf(rules, *worn.kind), &SkillDef::armorClass,
                                     party.armorSkills);
        }
    }
    // Each column bounded with what is in it (read from the exe).
    out.baseArmorClass = atLeast(rules.limits.minimumArmorClass, armorClass);
    out.armorClass = atLeast(rules.limits.minimumArmorClass, armorClass + character.armorClassBonus +
                                                                 buffPower(rules, character, "armorClass"));

    for (std::size_t i = 0; i < out.resistances.size(); ++i) {
        out.baseResistances[i] = character.resistances[i] + bonuses.resistances.at(i);
        out.resistances[i] = out.baseResistances[i] + character.resistanceBonuses[i] +
                             (i < kElements ? party.elementResistances : 0) + party.spellResistances.at(i);
    }
    return out;
}

namespace {

// The parts of the bonuses of the worn items, one for each slot that adds
// to the value `of` picks.
void itemParts(const CharacterRules& rules, const Character& character, std::vector<Modifier>& out,
               const auto& of) {
    for (std::size_t slot = 0; slot < kEquipmentSlots; ++slot) {
        const auto at = static_cast<EquipmentSlot>(slot);
        if (const int amount = of(slotBonuses(rules.itemBonuses, character, at)); amount != 0) {
            out.push_back(
                {.source = Modifier::Source::Item, .slot = at, .amount = amount, .amountMax = amount});
        }
    }
}

void addPart(std::vector<Modifier>& out, Modifier part) {
    if (part.amountMax == 0) {
        part.amountMax = part.amount;
    }
    if (part.amount != 0 || part.amountMax != 0) {
        out.push_back(std::move(part));
    }
}

// A statistic's part of a value by its effect, `each` the points a level (0:
// once): the effect of its lasting value (the age, the worn items, the
// hirelings), then what the temporary (potions, events, spells) and the main
// condition change of the effect, each its own part (the user's design).
void statisticParts(const CharacterRules& rules, const Character& character, int year,
                    const PartyBonuses& party, const EffectSummary& effects, Statistic statistic, int each,
                    std::vector<Modifier>& out) {
    using Source = Modifier::Source;
    const auto s = static_cast<std::size_t>(statistic);
    const int aged = character.statistics[s] * rules.age.percentOf(statistic, age(character, year)) / 100;
    const int lasting = aged + (effects.baseStatistics[s] - character.statistics[s]) +
                        (statistic == Statistic::Luck ? party.luck : 0);
    const int temporary =
        lasting + character.statisticBonuses[s] + buffPower(rules, character, statisticKey(statistic));
    const int full = effects.statistics[s];
    const int times = std::max(1, each);
    addPart(out, {.source = Source::Statistic,
                  .statistic = statistic,
                  .amount = times * rules.effectOf(lasting),
                  .each = each,
                  .value = lasting});
    addPart(out, {.source = Source::Bonus,
                  .statistic = statistic,
                  .amount = times * (rules.effectOf(temporary) - rules.effectOf(lasting)),
                  .each = each,
                  .value = temporary - lasting});
    addPart(out, {.source = Source::Condition,
                  .condition = effects.condition,
                  .statistic = statistic,
                  .amount = times * (rules.effectOf(full) - rules.effectOf(temporary)),
                  .each = each,
                  .value = full - temporary});
}

int sumOf(const std::vector<Modifier>& parts, bool most = false) {
    int sum = 0;
    for (const auto& part : parts) {
        sum += most ? part.amountMax : part.amount;
    }
    return sum;
}

// What raises the parts' sum to `total`, if they fall short of it.
void leastPart(std::vector<Modifier>& out, DamageRange total) {
    const int less = total.minimum - sumOf(out);
    const int lessMost = total.maximum - sumOf(out, true);
    if (less != 0 || lessMost != 0) {
        out.push_back({.source = Modifier::Source::Least, .amount = less, .amountMax = lessMost});
    }
}

// The parts of a blow or a shot of `weapon` (its dice and bonus, its
// skill, Might unless the skill ignores it), and of Heroism hand to hand.
void weaponParts(const CharacterRules& rules, const data::ItemTable& items, const Character& character,
                 int year, const EffectSummary& effects, const PartyBonuses& party, EquipmentSlot slot,
                 bool heroism, std::vector<Modifier>& out) {
    const auto weapon = wornIn(items, character, slot);
    const SkillDef* skill = weapon.kind != nullptr ? skillOf(rules, *weapon.kind) : nullptr;
    if (weapon.kind != nullptr) {
        auto dice = diceOf(weapon.kind->mod1);
        if (skill != nullptr && skill->key == rules.limits.extraDiceSkill &&
            slot == EquipmentSlot::MainHand && character.equipped(EquipmentSlot::OffHand) == nullptr) {
            dice.count += rules.limits.extraDice;
        }
        addPart(out, {.source = Modifier::Source::Item,
                      .slot = slot,
                      .amount = dice.count + weapon.kind->mod2,
                      .amountMax = (dice.count * dice.sides) + weapon.kind->mod2});
    }
    if (skill != nullptr) {
        addPart(out, {.source = Modifier::Source::Skill,
                      .slot = slot,
                      .key = skill->key,
                      .amount = skillBonus(rules, character, skill, &SkillDef::damage, party.weaponSkills),
                      .value = skillLevel(rules, character, skill, party.weaponSkills)});
    }
    if (skill == nullptr || !skill->ignoresMight) {
        statisticParts(rules, character, year, party, effects, Statistic::Might, 0, out);
    }
    if (heroism) {
        addPart(out, {.source = Modifier::Source::Spell,
                      .key = "damage",
                      .amount = buffPower(rules, character, "damage")});
    }
}

} // namespace

std::vector<Modifier> modifiersOf(const CharacterRules& rules, const data::ItemTable& items,
                                  const Character& character, int year, const PartyBonuses& party,
                                  ModifiedValue what, std::size_t index) {
    using Source = Modifier::Source;
    const auto effects = collectEffects(rules, items, character, year, party);
    std::vector<Modifier> out;
    const auto flat = [](int value) { return DamageRange{.minimum = value, .maximum = value}; };
    switch (what) {
    case ModifiedValue::Statistic: {
        if (index >= kStatistics) {
            break;
        }
        const auto s = static_cast<Statistic>(index);
        const auto base = character.statistics.at(index);
        const auto aged = base * rules.age.percentOf(s, age(character, year)) / 100;
        const ConditionDef* condition = effects.condition && *effects.condition < rules.conditions.size()
                                            ? &rules.conditions[*effects.condition]
                                            : nullptr;
        const auto percent = condition != nullptr ? condition->statisticPercents.at(index) : 100;
        addPart(out, {.source = Source::Base, .amount = base});
        addPart(out, {.source = Source::Age, .amount = aged - base});
        addPart(out, {.source = Source::Condition,
                      .condition = effects.condition,
                      .amount = (aged * percent / 100) - aged});
        addPart(out, {.source = Source::Bonus, .amount = character.statisticBonuses.at(index)});
        itemParts(rules, character, out, [index](const ItemBonuses& b) { return b.statistics.at(index); });
        if (s == Statistic::Luck) {
            addPart(out, {.source = Source::Hirelings, .amount = party.luck});
        }
        addPart(out, {.source = Source::Spell,
                      .key = std::string(statisticKey(s)),
                      .amount = buffPower(rules, character, statisticKey(s))});
        leastPart(out, flat(effects.statistics.at(index)));
        break;
    }
    case ModifiedValue::Resistance: {
        if (index >= effects.resistances.size()) {
            break;
        }
        constexpr std::array<std::string_view, 5> kResistances = {"fire", "cold", "electricity", "poison",
                                                                  "magic"};
        addPart(out, {.source = Source::Base, .amount = character.resistances.at(index)});
        itemParts(rules, character, out, [index](const ItemBonuses& b) { return b.resistances.at(index); });
        addPart(out, {.source = Source::Bonus, .amount = character.resistanceBonuses.at(index)});
        if (index < kElements) {
            addPart(out, {.source = Source::Hirelings, .amount = party.elementResistances});
        }
        addPart(out, {.source = Source::Spell,
                      .key = std::string(kResistances.at(index)),
                      .amount = party.spellResistances.at(index)});
        leastPart(out, flat(effects.resistances.at(index)));
        break;
    }
    case ModifiedValue::Level:
        addPart(out, {.source = Source::Base, .amount = character.level});
        addPart(out, {.source = Source::Bonus, .amount = character.levelBonus});
        itemParts(rules, character, out, [](const ItemBonuses& b) { return b.level; });
        leastPart(out, flat(effects.level));
        break;
    case ModifiedValue::HitPoints:
    case ModifiedValue::SpellPoints: {
        // As CharacterRules::hitPoints and spellPoints: the class's start,
        // its points a level times the level and the statistics' effect,
        // the skills that add them, then the items' bonuses.
        const bool hit = what == ModifiedValue::HitPoints;
        if (character.classLine >= rules.classes.size()) {
            break;
        }
        const auto& line = rules.classes[character.classLine];
        if (!hit && line.spellStatistics.empty()) {
            break;
        }
        const auto& points = hit ? line.hitPoints : line.spellPoints;
        const int each = points.perLevel.at(static_cast<std::size_t>(character.tier));
        addPart(out, {.source = Source::Base, .amount = points.base});
        addPart(out, {.source = Source::Class, .amount = each * character.level, .each = each});
        addPart(out, {.source = Source::Bonus, .amount = each * character.levelBonus});
        for (std::size_t slot = 0; slot < kEquipmentSlots; ++slot) {
            const auto at = static_cast<EquipmentSlot>(slot);
            const auto own = slotBonuses(rules.itemBonuses, character, at);
            addPart(out, {.source = Source::Item,
                          .slot = at,
                          .amount = (each * own.level) + (hit ? own.hitPoints : own.spellPoints)});
        }
        const std::vector<Statistic> by =
            hit ? std::vector<Statistic>{Statistic::Endurance} : line.spellStatistics;
        for (const auto statistic : by) {
            statisticParts(rules, character, year, party, effects, statistic, each, out);
        }
        const auto target = hit ? ClassPointsBonus::Target::HitPoints : ClassPointsBonus::Target::SpellPoints;
        for (std::size_t i = 0; i < character.skills.size() && i < rules.skills.size(); ++i) {
            const auto& bonus = rules.skills[i].classPoints;
            const auto& known = character.skills[i];
            if (bonus.target != target || known.mastery == Mastery::None) {
                continue;
            }
            addPart(out, {.source = Source::Skill,
                          .key = rules.skills[i].key,
                          .amount = known.level * each *
                                    bonus.byMastery.at(static_cast<std::size_t>(known.mastery) - 1),
                          .each = each,
                          .value = known.level});
        }
        const int full = hit ? effects.fullHitPoints : effects.fullSpellPoints;
        leastPart(out, {.minimum = full, .maximum = full});
        break;
    }
    case ModifiedValue::ArmorClass: {
        statisticParts(rules, character, year, party, effects, Statistic::Speed, 0, out);
        const auto main = wornIn(items, character, EquipmentSlot::MainHand);
        const auto mainUse = main.kind != nullptr ? useOf(*main.kind) : ItemUse::Other;
        const bool armed = mainUse == ItemUse::Melee || mainUse == ItemUse::MeleeOneOrTwoHands;
        for (std::size_t slot = 0; slot < kEquipmentSlots; ++slot) {
            const auto at = static_cast<EquipmentSlot>(slot);
            const auto worn = wornIn(items, character, at);
            int own = slotBonuses(rules.itemBonuses, character, at).armorClass;
            const auto use = worn.kind != nullptr ? useOf(*worn.kind) : ItemUse::Other;
            if (use == ItemUse::Worn) {
                own += parseNumber(worn.kind->mod1) + worn.kind->mod2;
            }
            addPart(out, {.source = Source::Item, .slot = at, .amount = own});
            if (worn.kind != nullptr && (use == ItemUse::Worn || (at == EquipmentSlot::MainHand && armed))) {
                const auto* skill = skillOf(rules, *worn.kind);
                addPart(out, {.source = Source::Skill,
                              .slot = at,
                              .key = skill != nullptr ? skill->key : std::string(),
                              .amount = skillBonus(rules, character, skill, &SkillDef::armorClass,
                                                   party.armorSkills),
                              .value = skillLevel(rules, character, skill, party.armorSkills)});
            }
        }
        addPart(out, {.source = Source::Bonus, .amount = character.armorClassBonus});
        addPart(out, {.source = Source::Spell,
                      .key = "armorClass",
                      .amount = buffPower(rules, character, "armorClass")});
        leastPart(out, flat(effects.armorClass));
        break;
    }
    case ModifiedValue::Attack:
    case ModifiedValue::Shoot: {
        const auto main = wornIn(items, character, EquipmentSlot::MainHand);
        const auto mainUse = main.kind != nullptr ? useOf(*main.kind) : ItemUse::Other;
        const bool armed = mainUse == ItemUse::Melee || mainUse == ItemUse::MeleeOneOrTwoHands;
        const SkillDef* mainSkill = armed ? skillOf(rules, *main.kind) : nullptr;
        const bool shot = what == ModifiedValue::Shoot;
        const bool fromBow = shot && (mainSkill == nullptr || !mainSkill->shoots);
        statisticParts(rules, character, year, party, effects, Statistic::Accuracy, 0, out);
        const auto slot = fromBow ? EquipmentSlot::Bow : EquipmentSlot::MainHand;
        const auto weapon = fromBow ? wornIn(items, character, EquipmentSlot::Bow) : main;
        const bool counts =
            fromBow ? weapon.kind != nullptr && useOf(*weapon.kind) == ItemUse::Missile : armed;
        if (counts) {
            const auto* skill = skillOf(rules, *weapon.kind);
            addPart(out,
                    {.source = Source::Skill,
                     .slot = slot,
                     .key = skill != nullptr ? skill->key : std::string(),
                     .amount = skillBonus(rules, character, skill, &SkillDef::attack, party.weaponSkills),
                     .value = skillLevel(rules, character, skill, party.weaponSkills)});
            addPart(out, {.source = Source::Item, .slot = slot, .amount = weapon.kind->mod2});
        }
        addPart(out,
                {.source = Source::Spell, .key = "attack", .amount = buffPower(rules, character, "attack")});
        leastPart(out, flat(shot ? effects.shoot : effects.attack));
        break;
    }
    case ModifiedValue::Damage:
    case ModifiedValue::ShootDamage: {
        if (what == ModifiedValue::ShootDamage && !effects.shootDamage) {
            break;
        }
        const auto main = wornIn(items, character, EquipmentSlot::MainHand);
        const auto mainUse = main.kind != nullptr ? useOf(*main.kind) : ItemUse::Other;
        const bool armed = mainUse == ItemUse::Melee || mainUse == ItemUse::MeleeOneOrTwoHands;
        const SkillDef* mainSkill = armed ? skillOf(rules, *main.kind) : nullptr;
        if (what == ModifiedValue::Damage) {
            if (armed) {
                weaponParts(rules, items, character, year, effects, party, EquipmentSlot::MainHand, true,
                            out);
                if (const auto left = leftHandDamage(items, character)) {
                    addPart(out, {.source = Source::Item,
                                  .slot = EquipmentSlot::OffHand,
                                  .amount = left->minimum,
                                  .amountMax = left->maximum});
                }
            } else {
                statisticParts(rules, character, year, party, effects, Statistic::Might, 0, out);
                addPart(out, {.source = Source::Spell,
                              .key = "damage",
                              .amount = buffPower(rules, character, "damage")});
            }
            leastPart(out, effects.damage);
        } else {
            const bool inHand = mainSkill != nullptr && mainSkill->shoots;
            weaponParts(rules, items, character, year, effects, party,
                        inHand ? EquipmentSlot::MainHand : EquipmentSlot::Bow, inHand, out);
            leastPart(out, *effects.shootDamage);
        }
        break;
    }
    }
    return out;
}

bool canAct(const Character& character, const CharacterRules& rules) {
    std::array<bool, kConditions> active{};
    for (std::size_t i = 0; i < kConditions; ++i) {
        active.at(i) = character.conditions.at(i) != 0;
    }
    return rules.canAct(active);
}

// `step` places from `from` round `count`, to the right or, with
// `direction` below 0, to the left (step at most count).
namespace {
std::size_t roundFrom(std::size_t from, std::size_t step, int direction, std::size_t count) {
    return (direction < 0 ? from + count - step : from + step) % count;
}
} // namespace

bool ready(const Character& character, const CharacterRules& rules) {
    return character.recovery <= 0 && canAct(character, rules);
}

std::optional<std::size_t> nextReady(std::span<const Character> characters, const CharacterRules& rules,
                                     std::size_t from, int direction) {
    for (std::size_t step = 1; step <= characters.size(); ++step) {
        const auto at = roundFrom(from, step, direction, characters.size());
        if (ready(characters[at], rules)) {
            return at;
        }
    }
    return std::nullopt;
}

std::optional<std::size_t> nextToAct(std::span<const Character> characters, const CharacterRules& rules,
                                     Statistic tie, std::vector<bool>& acted) {
    acted.resize(characters.size());
    std::optional<std::size_t> picked;
    for (std::size_t i = 0; i < characters.size(); ++i) {
        if (!canAct(characters[i], rules)) {
            acted[i] = true;
        } else if (characters[i].recovery <= 0 && !acted[i]) {
            acted[i] = true;
            picked = i;
            break;
        }
    }
    if (std::ranges::all_of(acted, [](bool one) { return one; })) {
        acted.assign(characters.size(), false);
    }
    if (picked) {
        return picked;
    }
    const auto at = static_cast<std::size_t>(tie);
    for (std::size_t i = 0; i < characters.size(); ++i) {
        if (ready(characters[i], rules) && (!picked || characters[i].statisticBonuses.at(at) >
                                                           characters[*picked].statisticBonuses.at(at))) {
            picked = i;
        }
    }
    return picked;
}

namespace {

// The skill word of an item in lower case (ITEMS.TXT's skill group).
std::string skillWordOf(const data::Item& item) {
    std::string word;
    for (const char c : item.skillGroup) {
        word += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    return word;
}

SkillLevel knownSkill(const CharacterRules& rules, const Character& character, std::string_view key) {
    const int index = rules.skillIndex(key);
    return index < 0 || std::cmp_greater_equal(index, character.skills.size())
               ? SkillLevel{}
               : character.skills[static_cast<std::size_t>(index)];
}

int roll(Dice dice, const Random& random) {
    int sum = 0;
    for (int i = 0; i < dice.count && dice.sides > 0; ++i) {
        sum += 1 + static_cast<int>(random(static_cast<std::size_t>(dice.sides)));
    }
    return sum;
}

} // namespace

int meleeDamage(const CharacterRules& rules, const CombatRules& combat, const data::ItemTable& items,
                const Character& character, const EffectSummary& effects, const PartyBonuses& party,
                const Random& random, int against) {
    constexpr std::size_t kHundred = 100;
    // One hand's weapon: its dice and bonus, many times now and then.
    const auto hand = [&](EquipmentSlot slot, bool main) {
        const auto weapon = wornIn(items, character, slot);
        if (weapon.kind == nullptr) {
            return 0;
        }
        const auto use = useOf(*weapon.kind);
        if (use != ItemUse::Melee && use != ItemUse::MeleeOneOrTwoHands) {
            return 0;
        }
        auto dice = diceOf(weapon.kind->mod1);
        const auto word = skillWordOf(*weapon.kind);
        if (main && word == rules.limits.extraDiceSkill &&
            character.equipped(EquipmentSlot::OffHand) == nullptr) {
            dice.count += rules.limits.extraDice;
        }
        int damage = (roll(dice, random) + weapon.kind->mod2) * slayTimes(combat, *weapon.item, against);
        if (const auto known = knownSkill(rules, character, word);
            word == combat.tripleSkill && known.mastery >= combat.tripleMastery &&
            std::cmp_less(random(kHundred), known.level)) {
            damage *= combat.tripleTimes;
        }
        return damage;
    };
    int damage = hand(EquipmentSlot::MainHand, true) + hand(EquipmentSlot::OffHand, false);
    // What the skill of the weapon in the main hand and Might add.
    const auto weapon = wornIn(items, character, EquipmentSlot::MainHand);
    const auto use = weapon.kind != nullptr ? useOf(*weapon.kind) : ItemUse::Other;
    const auto* skill =
        use == ItemUse::Melee || use == ItemUse::MeleeOneOrTwoHands ? skillOf(rules, *weapon.kind) : nullptr;
    damage += skillBonus(rules, character, skill, &SkillDef::damage, party.weaponSkills);
    if (skill == nullptr || !skill->ignoresMight) {
        damage += rules.effectOf(effects.statistics[static_cast<std::size_t>(Statistic::Might)]);
    }
    damage += buffPower(rules, character, "damage");
    if (combat.weakCondition >= 0 &&
        character.conditions.at(static_cast<std::size_t>(combat.weakCondition)) != 0) {
        damage /= 2;
    }
    return atLeast(rules.limits.minimumDamage, damage);
}

namespace {

// The recovery after an attack with the weapons of `slots` (the slowest of
// them, else `combat.unarmed`), as meleeRecovery tells.
int recoveryWith(const CharacterRules& rules, const CombatRules& combat, const data::ItemTable& items,
                 const Character& character, const EffectSummary& effects,
                 std::initializer_list<EquipmentSlot> slots) {
    const auto recoveryOf = [&](const data::Item& item) {
        const auto found = combat.recovery.find(skillWordOf(item));
        return found == combat.recovery.end() ? 0 : found->second;
    };
    // Eased by the mastery of the item's skill.
    const auto eased = [&](const data::Item& item) {
        const auto mastery = knownSkill(rules, character, skillWordOf(item)).mastery;
        const int percent =
            mastery == Mastery::None ? 100 : combat.armorEase.at(static_cast<std::size_t>(mastery) - 1);
        return recoveryOf(item) * percent / 100;
    };
    // The slowest weapon: the first slot's sets it, the others only if slower.
    int weapon = combat.unarmed;
    const data::Item* slowest = nullptr;
    int swift = 0;
    bool first = true;
    for (const auto slot : slots) {
        if (const auto held = wornIn(items, character, slot);
            held.kind != nullptr && (first || recoveryOf(*held.kind) > weapon)) {
            weapon = recoveryOf(*held.kind);
            slowest = held.kind;
            swift = bears(combat.swift, *held.item) ? combat.swiftRecovery : 0;
        }
        first = false;
    }
    int armor = 0;
    if (const auto worn = wornIn(items, character, EquipmentSlot::Armor); worn.kind != nullptr) {
        armor = eased(*worn.kind);
    }
    int shield = 0;
    if (const auto worn = wornIn(items, character, EquipmentSlot::OffHand);
        worn.kind != nullptr && equalsIgnoringCase(worn.kind->equipStat, "Shield")) {
        shield = eased(*worn.kind);
    }
    int quicker = 0;
    if (slowest != nullptr) {
        const auto word = skillWordOf(*slowest);
        const auto known = knownSkill(rules, character, word);
        if (std::ranges::find(combat.quickerSkills, word) != combat.quickerSkills.end() &&
            known.mastery >= Mastery::Expert) {
            quicker = known.level;
        }
    }
    const int speed = rules.effectOf(effects.statistics[static_cast<std::size_t>(Statistic::Speed)]);
    const int haste = hasted(rules, character) ? rules.buffs.hasteRecovery : 0;
    const int total = std::max(0, weapon + armor + shield - quicker - speed - haste - swift);
    return static_cast<int>(static_cast<float>(std::max(combat.leastRecovery, total)) * combat.recoveryScale);
}

} // namespace

std::optional<EquipmentSlot> slowestWeapon(const CombatRules& combat, const data::ItemTable& items,
                                           const Character& character) {
    const auto recoveryOf = [&](const data::Item& item) {
        const auto found = combat.recovery.find(skillWordOf(item));
        return found == combat.recovery.end() ? 0 : found->second;
    };
    std::optional<EquipmentSlot> slowest;
    int weapon = 0;
    for (const auto slot : {EquipmentSlot::MainHand, EquipmentSlot::OffHand}) {
        if (const auto held = wornIn(items, character, slot);
            held.kind != nullptr && (!slowest || recoveryOf(*held.kind) > weapon)) {
            weapon = recoveryOf(*held.kind);
            slowest = slot;
        }
    }
    return slowest;
}

int meleeRecovery(const CharacterRules& rules, const CombatRules& combat, const data::ItemTable& items,
                  const Character& character, const EffectSummary& effects) {
    return recoveryWith(rules, combat, items, character, effects,
                        {EquipmentSlot::MainHand, EquipmentSlot::OffHand});
}

int shotRecovery(const CharacterRules& rules, const CombatRules& combat, const data::ItemTable& items,
                 const Character& character, const EffectSummary& effects) {
    return recoveryWith(rules, combat, items, character, effects, {EquipmentSlot::Bow});
}

std::string_view mainHandSkill(const data::ItemTable& items, const Character& character) {
    const auto weapon = wornIn(items, character, EquipmentSlot::MainHand);
    return weapon.kind != nullptr ? std::string_view(weapon.kind->skillGroup) : std::string_view{};
}

bool hasBow(const data::ItemTable& items, const Character& character) {
    const auto bow = wornIn(items, character, EquipmentSlot::Bow);
    return bow.kind != nullptr && useOf(*bow.kind) == ItemUse::Missile;
}

std::optional<BlasterShot> blasterShot(const CharacterRules& rules, const CombatRules& combat,
                                       const data::ItemTable& items, const Character& character) {
    const auto weapon = wornIn(items, character, EquipmentSlot::MainHand);
    if (weapon.kind == nullptr || combat.blaster.skill.empty() ||
        skillWordOf(*weapon.kind) != combat.blaster.skill) {
        return std::nullopt;
    }
    const auto known = knownSkill(rules, character, combat.blaster.skill);
    return BlasterShot{.steady = known.mastery >= Mastery::Expert,
                       .bonus = known.mastery >= Mastery::Master ? known.level : 0};
}

int arrowDamage(const CombatRules& combat, const data::ItemTable& items, const Character& character,
                const Random& random, int against) {
    if (!hasBow(items, character)) {
        return 0;
    }
    const auto bow = wornIn(items, character, EquipmentSlot::Bow);
    int damage =
        (roll(diceOf(bow.kind->mod1), random) + bow.kind->mod2) * slayTimes(combat, *bow.item, against);
    if (combat.weakCondition >= 0 &&
        character.conditions.at(static_cast<std::size_t>(combat.weakCondition)) != 0) {
        damage /= 2;
    }
    return damage;
}

bool arrowsExplode(const CombatRules& combat, const data::ItemTable& items, const Character& character) {
    const auto bow = wornIn(items, character, EquipmentSlot::Bow);
    return bow.item != nullptr && bears(combat.explosion.bearers, *bow.item);
}

std::vector<WeaponPower> weaponPowers(const CombatRules& combat, const Character& character, bool bow) {
    std::vector<WeaponPower> out;
    const auto add = [&](EquipmentSlot slot) {
        const auto* item = character.equipped(slot);
        if (item == nullptr || (item->flags & kBroken) != 0) {
            return;
        }
        if (const auto own = combat.itemPowers.find(item->number); own != combat.itemPowers.end()) {
            out.push_back(own->second);
        }
        if (const auto own = combat.specialPowers.find(item->special); own != combat.specialPowers.end()) {
            out.push_back(own->second);
        }
    };
    if (bow) {
        add(EquipmentSlot::Bow);
    } else {
        add(EquipmentSlot::OffHand);
        add(EquipmentSlot::MainHand);
    }
    return out;
}

WeaponStun weaponStun(const CharacterRules& rules, const CombatRules& combat, const data::ItemTable& items,
                      const Character& character) {
    const auto weapon = wornIn(items, character, EquipmentSlot::MainHand);
    if (weapon.kind == nullptr) {
        return {};
    }
    const auto word = skillWordOf(*weapon.kind);
    const auto known = knownSkill(rules, character, word);
    if (known.mastery < combat.stun.mastery ||
        std::ranges::find(combat.stun.skills, word) == combat.stun.skills.end()) {
        return {};
    }
    return {.percent = known.level,
            .recovery = (combat.stun.perLevel * known.level) + combat.stun.plus,
            .push = combat.stun.push};
}

int arrowsOf(const CharacterRules& rules, const CombatRules& combat, const Character& character) {
    return knownSkill(rules, character, combat.moreArrowsSkill).mastery >= combat.moreArrowsMastery
               ? combat.moreArrows
               : 1;
}

bool canLearn(const Character& character, const CharacterRules& rules, std::string_view key) {
    const int index = rules.skillIndex(key);
    if (index < 0 || character.classLine >= rules.classes.size() ||
        rules.access(rules.classes[character.classLine], key) == SkillAccess::None) {
        return false;
    }
    const auto at = static_cast<std::size_t>(index);
    return at >= character.skills.size() || character.skills[at].mastery == Mastery::None;
}

int skillRaiseCost(const Character& character, std::size_t skill) {
    return skill < character.skills.size() ? character.skills[skill].level + 1 : 0;
}

SkillRaise canRaiseSkill(const Character& character, const CharacterRules& rules, std::size_t skill) {
    if (skill >= character.skills.size() || character.skills[skill].mastery == Mastery::None) {
        return SkillRaise::NotKnown;
    }
    if (character.skills[skill].level >= rules.maxSkillLevel) {
        return SkillRaise::Most;
    }
    return character.skillPoints < skillRaiseCost(character, skill) ? SkillRaise::NoPoints : SkillRaise::Can;
}

SkillRaise raiseSkill(Character& character, const CharacterRules& rules, std::size_t skill) {
    const auto can = canRaiseSkill(character, rules, skill);
    if (can == SkillRaise::Can) {
        character.skillPoints -= skillRaiseCost(character, skill);
        ++character.skills[skill].level;
    }
    return can;
}

bool hasSkillFor(const Character& character, const CharacterRules& rules, const data::Item& item) {
    const auto* skill = skillOf(rules, item);
    if (skill == nullptr) {
        return true;
    }
    const auto index = static_cast<std::size_t>(skill - rules.skills.data());
    return index < character.skills.size() && character.skills[index].mastery != Mastery::None;
}

bool mayHoldLeft(const CharacterRules& rules, const CombatRules& combat, const Character& character,
                 const data::Item& item) {
    const auto* skill = skillOf(rules, item);
    const auto use = useOf(item);
    if (skill == nullptr || (use != ItemUse::Melee && use != ItemUse::MeleeOneOrTwoHands) ||
        equalsIgnoringCase(item.equipStat, "Weapon2")) {
        return false;
    }
    const auto from = combat.leftHand.find(skill->key);
    const auto index = static_cast<std::size_t>(skill - rules.skills.data());
    return from != combat.leftHand.end() && index < character.skills.size() &&
           character.skills[index].mastery >= from->second;
}

std::optional<std::size_t> nextAble(std::span<const Character> characters, const CharacterRules& rules,
                                    std::size_t from, int direction) {
    const std::size_t count = characters.size();
    for (std::size_t step = 1; step <= count; ++step) {
        const std::size_t at = roundFrom(from, step, direction, count);
        if (canAct(characters[at], rules)) {
            return at;
        }
    }
    return std::nullopt;
}

int baseAge(const Character& character, int year) noexcept {
    return year - character.birthYear;
}

int age(const Character& character, int year) noexcept {
    return baseAge(character, year) + character.ageBonus;
}

namespace {

constexpr int kTiers = 3;

// A save keeps Speed before Accuracy (03).
constexpr std::array<std::pair<Statistic, data::SavedStatistic>, kStatistics> kSavedOrder = {{
    {Statistic::Might, data::SavedStatistic::Might},
    {Statistic::Intellect, data::SavedStatistic::Intellect},
    {Statistic::Personality, data::SavedStatistic::Personality},
    {Statistic::Endurance, data::SavedStatistic::Endurance},
    {Statistic::Accuracy, data::SavedStatistic::Accuracy},
    {Statistic::Speed, data::SavedStatistic::Speed},
    {Statistic::Luck, data::SavedStatistic::Luck},
}};

// `value` cut to what T holds.
template <typename T, typename From>
T cut(From value) noexcept {
    if (std::cmp_less(value, std::numeric_limits<T>::min())) {
        return std::numeric_limits<T>::min();
    }
    return std::cmp_greater(value, std::numeric_limits<T>::max()) ? std::numeric_limits<T>::max()
                                                                  : static_cast<T>(value);
}

// The spells a save counts the casts of a day of (read from the exe).
constexpr int kDivineIntervention = 88;
constexpr int kArmageddon = 98;

constexpr unsigned kBitsPerByte = 8;

} // namespace

data::SavedItem exportItem(const CharacterItem& item, data::SavedItem before) noexcept {
    before.number = item.number;
    before.bonus = item.bonus;
    before.bonusStrength = item.bonusStrength;
    before.special = item.special;
    before.charges = item.charges;
    before.flags = item.flags;
    before.maxCharges = item.maxCharges;
    return before;
}

CharacterItem importItem(const data::SavedItem& item) noexcept {
    return {.number = item.number,
            .bonus = item.bonus,
            .bonusStrength = item.bonusStrength,
            .special = item.special,
            .charges = item.charges,
            .flags = item.flags,
            .maxCharges = item.maxCharges};
}

data::SavedBuff exportBuff(const Buff& buff, const data::SavedBuff& before) noexcept {
    if (!buff.active()) {
        return before.expires == 0 ? before : data::SavedBuff{};
    }
    return {.expires = buff.expires,
            .power = cut<std::uint16_t>(buff.power),
            .mastery = cut<std::uint16_t>(buff.mastery),
            .picture = before.expires != 0 ? before.picture : std::uint16_t{0},
            .caster = cut<std::uint8_t>(buff.caster),
            .flags = static_cast<std::uint8_t>((before.flags & ~1U) | (buff.free ? 1U : 0U))};
}

Result<data::SavedCharacter> exportCharacter(const Character& character, const CharacterRules& rules,
                                             const data::SavedCharacter& before) {
    if (character.items.size() > data::SavedCharacter::kItems) {
        return makeError(
            std::format("{} items, a save holds {}", character.items.size(), data::SavedCharacter::kItems),
            character.name);
    }
    auto saved = before;
    saved.name = character.name;
    saved.face = character.face;
    saved.sex = character.sex;
    saved.classIndex =
        cut<std::uint8_t>((character.classLine * kTiers) + static_cast<std::size_t>(character.tier));
    for (const auto& [ours, theirs] : kSavedOrder) {
        const auto at = static_cast<std::size_t>(ours);
        saved.statistics.at(static_cast<std::size_t>(theirs)) = {
            .base = cut<std::int16_t>(character.statistics.at(at)),
            .bonus = cut<std::int16_t>(character.statisticBonuses.at(at))};
    }
    saved.levelBase = cut<std::int16_t>(character.level);
    saved.levelBonus = cut<std::int16_t>(character.levelBonus);
    saved.armorClassBonus = cut<std::int16_t>(character.armorClassBonus);
    saved.ageBonus = cut<std::int16_t>(character.ageBonus);
    saved.experience = character.experience;
    saved.birthYear = character.birthYear;
    saved.skillPoints = character.skillPoints;
    for (std::size_t i = 0; i < saved.skills.size() && i < rules.skills.size(); ++i) {
        const auto skill = i < character.skills.size() ? character.skills[i] : SkillLevel{};
        const int mastery = static_cast<int>(skill.mastery);
        if (saved.skillLevel(i) == skill.level && saved.skillMastery(i) == mastery) {
            continue;
        }
        constexpr int kMostLevel = 0x3F;
        auto value = static_cast<unsigned>(std::clamp(skill.level, 0, kMostLevel));
        if (value != 0 && mastery >= 2) {
            value |= mastery == 2 ? 0x40U : 0x80U;
        }
        saved.skills.at(i) = static_cast<std::uint8_t>(value);
    }
    for (std::size_t i = 0; i < saved.spells.size() && i < character.spells.size(); ++i) {
        saved.spells.at(i) = character.spells[i];
    }
    if (character.spellbookSchool) {
        saved.spellbookSchool = cut<std::uint8_t>(*character.spellbookSchool);
    } else {
        // The original opens the book at the school a save names, known or not.
        const auto schools =
            std::span(saved.skills)
                .subspan(data::SavedCharacter::kFirstSchoolSkill, data::SavedCharacter::kSchools);
        const auto first = std::ranges::find_if(schools, [](std::uint8_t skill) { return skill != 0; });
        if (first != schools.end()) {
            saved.spellbookSchool = static_cast<std::uint8_t>(first - schools.begin());
        }
    }
    saved.quickSpell = cut<std::uint8_t>(character.quickSpell);
    saved.awards = character.awards;
    saved.inventory = character.inventory;
    saved.equipment = character.equipment;
    saved.items.resize(data::SavedCharacter::kItems);
    for (std::size_t i = 0; i < saved.items.size(); ++i) {
        auto& item = saved.items[i];
        const auto ours = i < character.items.size() ? character.items[i] : CharacterItem{};
        const auto inSlot = [i](const auto& equipment) {
            return std::ranges::find(equipment, static_cast<std::int32_t>(i + 1)) - equipment.begin();
        };
        const auto slot = inSlot(character.equipment);
        // An item where it was keeps what is not known of it.
        if (item.number != ours.number || slot != inSlot(before.equipment)) {
            item = {};
            if (static_cast<std::size_t>(slot) < character.equipment.size()) {
                item.bodyLocation = static_cast<std::uint8_t>(slot + 1);
            }
        }
        item = exportItem(ours, item);
    }
    for (std::size_t i = 0; i < saved.resistances.size(); ++i) {
        saved.resistances.at(i) = {.base = cut<std::int16_t>(character.resistances.at(i)),
                                   .bonus = cut<std::int16_t>(character.resistanceBonuses.at(i))};
    }
    saved.conditions = character.conditions;
    for (std::size_t i = 0; i < saved.buffs.size(); ++i) {
        saved.buffs.at(i) = exportBuff(character.buffs.at(i), before.buffs.at(i));
    }
    saved.essences = character.essences;
    saved.hitPoints = character.hitPoints;
    saved.spellPoints = character.spellPoints;
    saved.recovery = cut<std::uint16_t>(character.recovery);
    saved.eventBits = {};
    for (const auto bit : character.eventBits) {
        const auto at = static_cast<std::size_t>(bit);
        if (bit >= 0 && at / kBitsPerByte < saved.eventBits.size()) {
            saved.eventBits.at(at / kBitsPerByte) |= static_cast<std::uint8_t>(0x80U >> (at % kBitsPerByte));
        }
    }
    const auto casts = [&character](int spell) {
        const auto found = character.castsToday.find(spell);
        return cut<std::uint8_t>(found != character.castsToday.end() ? found->second : 0);
    };
    saved.divineInterventions = casts(kDivineIntervention);
    saved.armageddons = casts(kArmageddon);
    return saved;
}

Result<Character> importCharacter(const data::SavedCharacter& saved, const CharacterRules& rules) {
    Character c;
    c.name = saved.name;
    c.face = saved.face;
    c.sex = saved.sex;
    c.classLine = saved.classIndex / kTiers;
    c.tier = saved.classIndex % kTiers;
    if (c.classLine >= rules.classes.size()) {
        return makeError(std::format("class {} is not of the rules", saved.classIndex), saved.name);
    }
    for (const auto& [ours, theirs] : kSavedOrder) {
        const auto& value = saved.statistics[static_cast<std::size_t>(theirs)];
        c.statistics[static_cast<std::size_t>(ours)] = value.base;
        c.statisticBonuses[static_cast<std::size_t>(ours)] = value.bonus;
    }
    c.level = saved.levelBase;
    c.levelBonus = saved.levelBonus;
    c.armorClassBonus = saved.armorClassBonus;
    c.ageBonus = saved.ageBonus;
    c.experience = saved.experience;
    c.birthYear = saved.birthYear;
    c.skillPoints = saved.skillPoints;
    c.skills.resize(rules.skills.size());
    for (std::size_t i = 0; i < c.skills.size() && i < saved.skills.size(); ++i) {
        const auto mastery = saved.skillMastery(i);
        c.skills[i] = {.level = saved.skillLevel(i), .mastery = static_cast<Mastery>(mastery)};
    }
    c.spells.assign(saved.spells.begin(), saved.spells.end());
    c.spellbookSchool = saved.spellbookSchool;
    c.quickSpell = saved.quickSpell;
    c.awards = saved.awards;
    c.items.reserve(saved.items.size());
    for (const auto& item : saved.items) {
        c.items.push_back(importItem(item));
    }
    c.inventory = saved.inventory;
    c.equipment = saved.equipment;
    for (std::size_t i = 0; i < c.resistances.size(); ++i) {
        c.resistances[i] = saved.resistances[i].base;
        c.resistanceBonuses[i] = saved.resistances[i].bonus;
    }
    c.conditions = saved.conditions;
    for (std::size_t i = 0; i < c.buffs.size(); ++i) {
        const auto& buff = saved.buffs.at(i);
        c.buffs.at(i) = {.expires = buff.expires,
                         .power = buff.power,
                         .mastery = buff.mastery,
                         .caster = buff.caster,
                         .free = (buff.flags & 1U) != 0};
    }
    c.essences = saved.essences;
    c.hitPoints = saved.hitPoints;
    c.spellPoints = saved.spellPoints;
    c.recovery = saved.recovery;
    for (std::size_t bit = 0; bit < saved.eventBits.size() * kBitsPerByte; ++bit) {
        if ((saved.eventBits.at(bit / kBitsPerByte) & (0x80U >> (bit % kBitsPerByte))) != 0) {
            c.eventBits.insert(static_cast<std::int32_t>(bit));
        }
    }
    if (saved.divineInterventions != 0) {
        c.castsToday[kDivineIntervention] = saved.divineInterventions;
    }
    if (saved.armageddons != 0) {
        c.castsToday[kArmageddon] = saved.armageddons;
    }
    return c;
}

void putBuff(Buff& slot, const Buff& buff) noexcept {
    if (slot.active() && buff.expires < slot.expires) {
        return;
    }
    slot = buff;
}

int buffPower(const CharacterRules& rules, const Character& character, std::string_view name) {
    const auto slot = rules.buffs.slot(name);
    if (!slot || *slot >= character.buffs.size() || !character.buffs.at(*slot).active()) {
        return 0;
    }
    return character.buffs.at(*slot).power;
}

bool hasted(const CharacterRules& rules, const Character& character) {
    const auto slot = rules.buffs.slot("haste");
    return slot && *slot < character.buffs.size() && character.buffs.at(*slot).active();
}

void partyBuffBonuses(const CharacterRules& rules, const Buffs& buffs, PartyBonuses& bonuses) {
    constexpr std::array<std::string_view, 5> kResistances = {"fire", "cold", "electricity", "poison",
                                                              "magic"};
    for (std::size_t i = 0; i < kResistances.size(); ++i) {
        const auto slot = rules.buffs.slot(kResistances.at(i), true);
        if (slot && *slot < buffs.size() && buffs.at(*slot).active()) {
            bonuses.spellResistances.at(i) += buffs.at(*slot).power;
        }
    }
}

bool casterKeepsUp(const Buff& buff, std::span<const Character> party) {
    if (!buff.active()) {
        return false;
    }
    if (buff.free) {
        return true;
    }
    const auto caster = static_cast<std::size_t>(buff.caster - 1);
    return buff.caster > 0 && caster < party.size() && party[caster].spellPoints > 0;
}

bool drainBuff(const Buff& buff, std::span<Character> party, std::int64_t from, std::int64_t to,
               int everyMinutes, std::int64_t ticksPerMinute) {
    if (!buff.active() || buff.free || everyMinutes <= 0 || ticksPerMinute <= 0 || to <= from) {
        return true;
    }
    const std::int64_t every = everyMinutes * ticksPerMinute;
    const auto taken = static_cast<int>((to / every) - (from / every));
    const auto caster = static_cast<std::size_t>(buff.caster - 1);
    if (taken == 0 || buff.caster <= 0 || caster >= party.size()) {
        return true;
    }
    auto& points = party[caster].spellPoints;
    points -= taken;
    if (points < 0) {
        points = 0;
        return false;
    }
    return true;
}

void expireBuffs(const CharacterRules& rules, std::span<Character> party, Buffs& partyBuffs,
                 std::int64_t now) {
    const auto haste = rules.buffs.slot("haste");
    for (auto& character : party) {
        for (std::size_t i = 0; i < character.buffs.size(); ++i) {
            auto& buff = character.buffs.at(i);
            if (!buff.active() || now <= buff.expires) {
                continue;
            }
            buff = {};
            if (haste && i == *haste && rules.buffs.hasteEnds) {
                character.conditions.at(*rules.buffs.hasteEnds) = std::max<std::int64_t>(now, 1);
            }
        }
    }
    for (auto& buff : partyBuffs) {
        if (buff.active() && now > buff.expires) {
            buff = {};
        }
    }
    // Those their caster holds up (Fly, Water Walk) end with the caster out
    // of action, unless given free.
    for (const auto& [name, minutes] : rules.buffs.drainMinutes) {
        const auto slot = rules.buffs.slot(name, true);
        if (!slot || *slot >= partyBuffs.size()) {
            continue;
        }
        auto& buff = partyBuffs.at(*slot);
        const auto caster = static_cast<std::size_t>(buff.caster - 1);
        if (buff.active() && !buff.free && buff.caster > 0 && caster < party.size() &&
            !canAct(party[caster], rules)) {
            buff = {};
        }
    }
}

} // namespace mm6r::rules
