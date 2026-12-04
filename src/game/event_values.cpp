#include "mm6r/game/event_values.h"

#include "mm6r/data/evt.h"
#include "mm6r/rules/classes.h"

#include <algorithm>
#include <cstddef>

namespace mm6r::game {

namespace {

using data::EvtVariable;
using Change = EventHost::Change;

// The most Add makes of a statistic, a resistance, a bonus or the level
// (read from the exe).
constexpr int kMostAdded = 255;
// The most experience Add makes (read from the exe).
constexpr std::int64_t kMostExperience = 4'000'000'000;

// The value of `character` that `variable` names as a plain number Add caps
// at kMostAdded; null for any other.
int* cappedValue(rules::Character& character, std::uint8_t variable) {
    using rules::Statistic;
    const auto statistic = [&character](Statistic which, bool bonus) {
        auto& values = bonus ? character.statisticBonuses : character.statistics;
        return &values.at(static_cast<std::size_t>(which));
    };
    // The resistances as saves keep them: fire, cold, electricity, poison, magic.
    switch (static_cast<EvtVariable>(variable)) {
    case EvtVariable::ArmorClassBonus:
        return &character.armorClassBonus;
    case EvtVariable::LevelBase:
        return &character.level;
    case EvtVariable::LevelBonus:
        return &character.levelBonus;
    case EvtVariable::MightBonus:
        return statistic(Statistic::Might, true);
    case EvtVariable::IntellectBonus:
        return statistic(Statistic::Intellect, true);
    case EvtVariable::PersonalityBonus:
        return statistic(Statistic::Personality, true);
    case EvtVariable::EnduranceBonus:
        return statistic(Statistic::Endurance, true);
    case EvtVariable::SpeedBonus:
        return statistic(Statistic::Speed, true);
    case EvtVariable::AccuracyBonus:
        return statistic(Statistic::Accuracy, true);
    case EvtVariable::LuckBonus:
        return statistic(Statistic::Luck, true);
    case EvtVariable::MightBase:
        return statistic(Statistic::Might, false);
    case EvtVariable::IntellectBase:
        return statistic(Statistic::Intellect, false);
    case EvtVariable::PersonalityBase:
        return statistic(Statistic::Personality, false);
    case EvtVariable::EnduranceBase:
        return statistic(Statistic::Endurance, false);
    case EvtVariable::SpeedBase:
        return statistic(Statistic::Speed, false);
    case EvtVariable::AccuracyBase:
        return statistic(Statistic::Accuracy, false);
    case EvtVariable::LuckBase:
        return statistic(Statistic::Luck, false);
    case EvtVariable::FireResistanceBase:
        return character.resistances.data();
    case EvtVariable::ColdResistanceBase:
        return &character.resistances.at(1);
    case EvtVariable::ElectricityResistanceBase:
        return &character.resistances.at(2);
    case EvtVariable::PoisonResistanceBase:
        return &character.resistances.at(3);
    case EvtVariable::MagicResistanceBase:
        return &character.resistances.at(4);
    case EvtVariable::FireResistanceBonus:
        return character.resistanceBonuses.data();
    case EvtVariable::ColdResistanceBonus:
        return &character.resistanceBonuses.at(1);
    case EvtVariable::ElectricityResistanceBonus:
        return &character.resistanceBonuses.at(2);
    case EvtVariable::PoisonResistanceBonus:
        return &character.resistanceBonuses.at(3);
    case EvtVariable::MagicResistanceBonus:
        return &character.resistanceBonuses.at(4);
    default:
        return nullptr;
    }
}

// The condition `variable` names; nullopt for another variable.
std::optional<std::size_t> conditionOf(std::uint8_t variable) {
    const auto first = static_cast<std::uint8_t>(EvtVariable::FirstCondition);
    const auto last = static_cast<std::uint8_t>(EvtVariable::LastCondition);
    if (variable < first || variable > last || variable - first >= static_cast<int>(rules::kConditions)) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(variable - first);
}

// The skill `variable` names, by the exe's number; nullopt for another variable.
std::optional<std::size_t> skillOf(std::uint8_t variable) {
    const auto first = static_cast<std::uint8_t>(EvtVariable::FirstSkill);
    const auto last = static_cast<std::uint8_t>(EvtVariable::LastSkill);
    if (variable < first || variable > last) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(variable - first);
}

// The byte of a save a skill is kept as, and the skill of a byte.
constexpr int kSkillLevel = 0x3F;
constexpr int kExpert = 0x40;
constexpr int kMaster = 0x80;

int skillByte(const rules::SkillLevel& skill) {
    int byte = skill.level & kSkillLevel;
    if (skill.mastery == rules::Mastery::Expert) {
        byte |= kExpert;
    } else if (skill.mastery == rules::Mastery::Master) {
        byte |= kMaster;
    }
    return byte;
}

// The value of a statistic with all that raises it; nullopt for another variable.
std::optional<int> fullStatistic(std::uint8_t variable, const CharacterEventContext& context) {
    using rules::Statistic;
    constexpr std::array kOrder = {Statistic::Might,     Statistic::Intellect, Statistic::Personality,
                                   Statistic::Endurance, Statistic::Speed,     Statistic::Accuracy,
                                   Statistic::Luck};
    const auto first = static_cast<std::uint8_t>(EvtVariable::Might);
    if (variable < first || variable > static_cast<std::uint8_t>(EvtVariable::Luck)) {
        return std::nullopt;
    }
    const auto which = kOrder.at(static_cast<std::size_t>(variable - first));
    return context.statistics.at(static_cast<std::size_t>(which));
}

constexpr int kTiers = 3;

} // namespace

bool characterVariable(std::uint8_t variable) noexcept {
    const auto within = [variable](EvtVariable first, EvtVariable last) {
        return variable >= static_cast<std::uint8_t>(first) && variable <= static_cast<std::uint8_t>(last);
    };
    return within(EvtVariable::Sex, EvtVariable::FullSpellPoints) ||
           within(EvtVariable::ArmorClassBonus, EvtVariable::Experience) ||
           within(EvtVariable::MightBonus, EvtVariable::Luck) ||
           within(EvtVariable::FirstSkill, EvtVariable::LastSkill) ||
           variable == static_cast<std::uint8_t>(EvtVariable::SkillPoints) ||
           within(EvtVariable::FireResistanceBase, EvtVariable::MagicResistanceBonus) ||
           within(EvtVariable::FirstCondition, EvtVariable::NoConditions) ||
           variable == static_cast<std::uint8_t>(EvtVariable::CharacterBits);
}

bool compareCharacter(const rules::Character& character, std::uint8_t variable, std::int32_t value,
                      const CharacterEventContext& context) {
    if (const auto condition = conditionOf(variable)) {
        return character.conditions.at(*condition) != 0;
    }
    if (const auto skill = skillOf(variable)) {
        return *skill < character.skills.size() && skillByte(character.skills[*skill]) >= value;
    }
    if (const auto number = fullStatistic(variable, context)) {
        return *number >= value;
    }
    switch (static_cast<EvtVariable>(variable)) {
    case EvtVariable::Sex:
        return std::cmp_equal(character.sex, value);
    case EvtVariable::Class:
        return (static_cast<int>(character.classLine) * kTiers) + character.tier == value;
    case EvtVariable::Awards:
        return value >= 0 && character.hasAward(static_cast<std::size_t>(value));
    case EvtVariable::SkillPoints:
        return character.skillPoints >= value;
    case EvtVariable::HitPoints:
        return character.hitPoints >= value;
    case EvtVariable::FullHitPoints:
        return character.hitPoints >= context.fullHitPoints;
    case EvtVariable::SpellPoints:
        return character.spellPoints >= value;
    case EvtVariable::FullSpellPoints:
        return character.spellPoints >= context.fullSpellPoints;
    case EvtVariable::Experience:
        return character.experience >= value;
    case EvtVariable::AgeBonus:
        return context.year - character.birthYear + character.ageBonus >= value;
    case EvtVariable::NoConditions:
        return std::ranges::all_of(character.conditions, [](std::int64_t since) { return since == 0; });
    case EvtVariable::CharacterBits:
        return character.eventBits.contains(value);
    default:
        break;
    }
    auto copy = character;
    const auto* number = cappedValue(copy, variable);
    return number != nullptr && *number >= value;
}

std::string_view eventReaction(std::uint8_t variable, Change how) noexcept {
    using enum EvtVariable;
    const auto within = [variable](EvtVariable first, EvtVariable last) {
        return variable >= static_cast<std::uint8_t>(first) && variable <= static_cast<std::uint8_t>(last);
    };
    const bool subtract = how == Change::Subtract;
    switch (static_cast<EvtVariable>(variable)) {
    case Awards:
        return subtract ? std::string_view() : "award";
    case QuestBits:
        return subtract ? "award" : "questBit";
    default:
        break;
    }
    // Subtract takes the first two resistances' bonuses for base values
    // (the exe's).
    if (within(MightBase, LuckBase) || within(FireResistanceBase, MagicResistanceBase) ||
        (subtract && within(FireResistanceBonus, ElectricityResistanceBonus))) {
        return "baseValue";
    }
    if (within(MightBonus, LuckBonus) || within(Might, Luck) ||
        within(subtract ? ColdResistanceBonus : FireResistanceBonus, MagicResistanceBonus)) {
        return "bonus";
    }
    return {};
}

void changeCharacter(rules::Character& character, std::uint8_t variable, Change how, std::int32_t value,
                     const CharacterEventContext& context) {
    if (const auto condition = conditionOf(variable)) {
        character.conditions.at(*condition) = how == Change::Subtract ? 0 : context.now;
        return;
    }
    if (const auto skill = skillOf(variable)) {
        // Set gives a level, or from 0x40 on a mastery, and keeps the other
        // (the exe's two masks stand the wrong way round there: its own
        // level is kept and the mastery lost).
        if (how != Change::Set || *skill >= character.skills.size()) {
            return;
        }
        auto& known = character.skills[*skill];
        if (value < kExpert) {
            known.level = value;
            known.mastery = std::max(known.mastery, rules::Mastery::Basic);
        } else {
            known.mastery = (value & kMaster) != 0 ? rules::Mastery::Master : rules::Mastery::Expert;
        }
        return;
    }
    if (fullStatistic(variable, context)) {
        return;
    }
    switch (static_cast<EvtVariable>(variable)) {
    case EvtVariable::Sex:
        return;
    case EvtVariable::Class:
        if (how != Change::Subtract && value >= 0) {
            character.classLine = static_cast<std::size_t>(value / kTiers);
            character.tier = value % kTiers;
        }
        return;
    case EvtVariable::Awards:
        if (value >= 0 && how != Change::Subtract) {
            character.giveAward(static_cast<std::size_t>(value));
        } else if (value >= 0) {
            character.takeAward(static_cast<std::size_t>(value));
        }
        return;
    case EvtVariable::SkillPoints:
        if (how == Change::Add) {
            character.skillPoints += value;
        } else if (how == Change::Subtract) {
            character.skillPoints = std::max(character.skillPoints - value, 0);
        } else {
            character.skillPoints = value;
        }
        return;
    case EvtVariable::HitPoints:
        if (how == Change::Add) {
            character.hitPoints = std::min(character.hitPoints + value, context.fullHitPoints);
        } else if (how == Change::Set) {
            character.hitPoints = value;
        } else if (context.hurt) {
            context.hurt(character, value);
        }
        return;
    case EvtVariable::FullHitPoints:
        if (how != Change::Subtract) {
            character.hitPoints = context.fullHitPoints;
        }
        return;
    case EvtVariable::SpellPoints:
        if (how == Change::Add) {
            character.spellPoints = std::min(character.spellPoints + value, context.fullSpellPoints);
        } else if (how == Change::Set) {
            character.spellPoints = value;
        } else {
            character.spellPoints = std::max(0, character.spellPoints - value);
        }
        return;
    case EvtVariable::FullSpellPoints:
        if (how != Change::Subtract) {
            character.spellPoints = context.fullSpellPoints;
        }
        return;
    case EvtVariable::AgeBonus:
        if (how == Change::Add) {
            character.ageBonus += value;
        } else if (how == Change::Subtract) {
            character.ageBonus -= value;
        } else {
            character.ageBonus = value;
        }
        return;
    case EvtVariable::Experience:
        if (how == Change::Add) {
            character.experience = std::min(character.experience + value, kMostExperience);
        } else if (how == Change::Subtract) {
            character.experience -= value;
        } else {
            character.experience = value;
        }
        return;
    case EvtVariable::NoConditions:
        if (how != Change::Subtract) {
            character.conditions.fill(0);
        }
        return;
    case EvtVariable::CharacterBits:
        if (how == Change::Subtract) {
            character.eventBits.erase(value);
        } else {
            character.eventBits.insert(value);
        }
        return;
    default:
        break;
    }
    if (auto* number = cappedValue(character, variable)) {
        // Set keeps the value's low byte (read from the exe).
        constexpr int kByte = 0xFF;
        if (how == Change::Add) {
            *number = std::min(*number + value, kMostAdded);
        } else if (how == Change::Subtract) {
            *number -= value;
        } else {
            *number = value & kByte;
        }
    }
}

} // namespace mm6r::game
