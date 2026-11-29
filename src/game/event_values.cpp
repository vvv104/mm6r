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

} // namespace

bool characterVariable(std::uint8_t variable) noexcept {
    const auto within = [variable](EvtVariable first, EvtVariable last) {
        return variable >= static_cast<std::uint8_t>(first) && variable <= static_cast<std::uint8_t>(last);
    };
    return within(EvtVariable::HitPoints, EvtVariable::FullSpellPoints) ||
           within(EvtVariable::ArmorClassBonus, EvtVariable::AgeBonus) ||
           variable == static_cast<std::uint8_t>(EvtVariable::Experience) ||
           within(EvtVariable::MightBonus, EvtVariable::LuckBase) ||
           within(EvtVariable::FireResistanceBase, EvtVariable::MagicResistanceBonus) ||
           within(EvtVariable::FirstCondition, EvtVariable::NoConditions) ||
           variable == static_cast<std::uint8_t>(EvtVariable::CharacterBits);
}

bool compareCharacter(const rules::Character& character, std::uint8_t variable, std::int32_t value,
                      const CharacterEventContext& context) {
    if (const auto condition = conditionOf(variable)) {
        return character.conditions.at(*condition) != 0;
    }
    switch (static_cast<EvtVariable>(variable)) {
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

void changeCharacter(rules::Character& character, std::uint8_t variable, Change how, std::int32_t value,
                     const CharacterEventContext& context) {
    if (const auto condition = conditionOf(variable)) {
        character.conditions.at(*condition) = how == Change::Subtract ? 0 : context.now;
        return;
    }
    switch (static_cast<EvtVariable>(variable)) {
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
