#include "mm6r/data/evt.h"
#include "mm6r/game/event_values.h"
#include "mm6r/rules/classes.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>

using mm6r::data::EvtVariable;
using mm6r::game::changeCharacter;
using mm6r::game::CharacterEventContext;
using mm6r::game::compareCharacter;
using Change = mm6r::game::EventHost::Change;

namespace {

constexpr auto var(EvtVariable variable) {
    return static_cast<std::uint8_t>(variable);
}

std::size_t index(mm6r::rules::Statistic statistic) {
    return static_cast<std::size_t>(statistic);
}

} // namespace

TEST_CASE("the events add to hit and spell points up to full and take spell points down to 0") {
    mm6r::rules::Character character;
    character.hitPoints = 40;
    character.spellPoints = 5;
    const CharacterEventContext context{
        .fullHitPoints = 50, .fullSpellPoints = 20, .now = 100, .hurt = {}, .damage = {}, .year = 0};
    changeCharacter(character, var(EvtVariable::HitPoints), Change::Add, 25, context);
    CHECK(character.hitPoints == 50);
    changeCharacter(character, var(EvtVariable::SpellPoints), Change::Add, 10, context);
    CHECK(character.spellPoints == 15);
    changeCharacter(character, var(EvtVariable::SpellPoints), Change::Subtract, 30, context);
    CHECK(character.spellPoints == 0);
    CHECK(compareCharacter(character, var(EvtVariable::FullHitPoints), 0, context));
    CHECK_FALSE(compareCharacter(character, var(EvtVariable::FullSpellPoints), 0, context));
    changeCharacter(character, var(EvtVariable::FullSpellPoints), Change::Set, 0, context);
    CHECK(character.spellPoints == 20);
}

TEST_CASE("the events' changes make the characters react, as the exe's") {
    using mm6r::data::EvtVariable;
    using Change = mm6r::game::EventHost::Change;
    const auto of = [](EvtVariable variable, Change how) {
        return mm6r::game::eventReaction(static_cast<std::uint8_t>(variable), how);
    };
    CHECK(of(EvtVariable::Awards, Change::Add) == "award");
    CHECK(of(EvtVariable::Awards, Change::Subtract).empty());
    CHECK(of(EvtVariable::QuestBits, Change::Set) == "questBit");
    CHECK(of(EvtVariable::QuestBits, Change::Subtract) == "award");
    CHECK(of(EvtVariable::MightBase, Change::Add) == "baseValue");
    CHECK(of(EvtVariable::MagicResistanceBase, Change::Set) == "baseValue");
    CHECK(of(EvtVariable::LuckBonus, Change::Add) == "bonus");
    CHECK(of(EvtVariable::Speed, Change::Add) == "bonus");
    CHECK(of(EvtVariable::FireResistanceBonus, Change::Add) == "bonus");
    CHECK(of(EvtVariable::FireResistanceBonus, Change::Subtract) == "baseValue");
    CHECK(of(EvtVariable::MagicResistanceBonus, Change::Subtract) == "bonus");
    CHECK(of(EvtVariable::HitPoints, Change::Add).empty());
}

TEST_CASE("taking hit points away hurts as harm does") {
    mm6r::rules::Character character;
    int hurt = 0;
    const CharacterEventContext context{
        .fullHitPoints = 50,
        .fullSpellPoints = 0,
        .now = 0,
        .hurt = [&hurt](mm6r::rules::Character&, int amount) { hurt += amount; },
        .damage = {},
        .year = 0};
    changeCharacter(character, var(EvtVariable::HitPoints), Change::Subtract, 25, context);
    CHECK(hurt == 25);
}

TEST_CASE("the events set temporary bonuses, add to base values and compare them") {
    using mm6r::rules::Statistic;
    mm6r::rules::Character character;
    character.statistics.at(index(Statistic::Luck)) = 14;
    const CharacterEventContext context{
        .fullHitPoints = 0, .fullSpellPoints = 0, .now = 0, .hurt = {}, .damage = {}, .year = 0};
    CHECK_FALSE(compareCharacter(character, var(EvtVariable::LuckBase), 15, context));
    changeCharacter(character, var(EvtVariable::LuckBase), Change::Add, 2, context);
    CHECK(character.statistics.at(index(Statistic::Luck)) == 16);
    CHECK(compareCharacter(character, var(EvtVariable::LuckBase), 15, context));
    // A well's temporary Speed and Accuracy, in the order of the saves.
    changeCharacter(character, var(EvtVariable::SpeedBonus), Change::Set, 10, context);
    changeCharacter(character, var(EvtVariable::AccuracyBonus), Change::Set, 20, context);
    CHECK(character.statisticBonuses.at(index(Statistic::Speed)) == 10);
    CHECK(character.statisticBonuses.at(index(Statistic::Accuracy)) == 20);
    CHECK(compareCharacter(character, var(EvtVariable::SpeedBonus), 10, context));
    // Electricity is third as saves keep the resistances.
    changeCharacter(character, var(EvtVariable::ElectricityResistanceBonus), Change::Set, 5, context);
    CHECK(character.resistanceBonuses.at(2) == 5);
    changeCharacter(character, var(EvtVariable::ArmorClassBonus), Change::Set, 40, context);
    changeCharacter(character, var(EvtVariable::LevelBonus), Change::Set, 30, context);
    CHECK(character.armorClassBonus == 40);
    CHECK(character.levelBonus == 30);
    // Add stops at 255.
    changeCharacter(character, var(EvtVariable::MightBase), Change::Add, 1000, context);
    CHECK(character.statistics.at(index(Statistic::Might)) == 255);
}

TEST_CASE("the events begin and end conditions, and set the character's bits") {
    mm6r::rules::Character character;
    const CharacterEventContext context{
        .fullHitPoints = 0, .fullSpellPoints = 0, .now = 777, .hurt = {}, .damage = {}, .year = 0};
    // Poison, severe: the eleventh condition.
    const auto poison = static_cast<std::uint8_t>(var(EvtVariable::FirstCondition) + 10);
    changeCharacter(character, poison, Change::Set, 0, context);
    CHECK(character.conditions.at(10) == 777);
    CHECK(compareCharacter(character, poison, 0, context));
    changeCharacter(character, poison, Change::Subtract, 0, context);
    CHECK(character.conditions.at(10) == 0);
    changeCharacter(character, poison, Change::Add, 0, context);
    changeCharacter(character, var(EvtVariable::NoConditions), Change::Set, 0, context);
    CHECK(character.conditions.at(10) == 0);

    CHECK_FALSE(compareCharacter(character, var(EvtVariable::CharacterBits), 3, context));
    changeCharacter(character, var(EvtVariable::CharacterBits), Change::Set, 3, context);
    CHECK(compareCharacter(character, var(EvtVariable::CharacterBits), 3, context));
    CHECK_FALSE(compareCharacter(character, var(EvtVariable::CharacterBits), 4, context));
}

TEST_CASE("the events add experience and set the age bonus") {
    mm6r::rules::Character character;
    character.ageBonus = 20;
    const CharacterEventContext context{
        .fullHitPoints = 0, .fullSpellPoints = 0, .now = 0, .hurt = {}, .damage = {}, .year = 0};
    changeCharacter(character, var(EvtVariable::Experience), Change::Add, 5000, context);
    CHECK(character.experience == 5000);
    CHECK(compareCharacter(character, var(EvtVariable::Experience), 5000, context));
    changeCharacter(character, var(EvtVariable::AgeBonus), Change::Set, 0, context);
    CHECK(character.ageBonus == 0);
}

TEST_CASE("the events compare the age: the year less the year of birth, and the bonus") {
    mm6r::rules::Character character;
    character.birthYear = 1140;
    character.ageBonus = 5;
    const CharacterEventContext context{
        .fullHitPoints = 0, .fullSpellPoints = 0, .now = 0, .hurt = {}, .damage = {}, .year = 1165};
    CHECK(compareCharacter(character, var(EvtVariable::AgeBonus), 30, context));
    CHECK_FALSE(compareCharacter(character, var(EvtVariable::AgeBonus), 31, context));
}

TEST_CASE("characterVariable tells the characters' variables from the party's and the map's") {
    using mm6r::game::characterVariable;
    CHECK(characterVariable(var(EvtVariable::HitPoints)));
    CHECK(characterVariable(var(EvtVariable::MightBonus)));
    CHECK(characterVariable(var(EvtVariable::LastCondition)));
    CHECK(characterVariable(var(EvtVariable::CharacterBits)));
    CHECK_FALSE(characterVariable(var(EvtVariable::Gold)));
    CHECK_FALSE(characterVariable(var(EvtVariable::Autonotes)));
    CHECK_FALSE(characterVariable(var(EvtVariable::FirstMapVariable)));
}

TEST_CASE("the class, awards, skills and statistics of a character as events see them") {
    using mm6r::data::EvtVariable;
    using mm6r::game::EventHost;
    mm6r::rules::Character character;
    mm6r::game::CharacterEventContext context;
    context.statistics[static_cast<std::size_t>(mm6r::rules::Statistic::Speed)] = 20;
    const auto compare = [&](EvtVariable variable, int value) {
        return mm6r::game::compareCharacter(character, static_cast<std::uint8_t>(variable), value, context);
    };
    const auto change = [&](EvtVariable variable, EventHost::Change how, int value) {
        mm6r::game::changeCharacter(character, static_cast<std::uint8_t>(variable), how, value, context);
    };
    CHECK(mm6r::game::characterVariable(static_cast<std::uint8_t>(EvtVariable::Class)));
    character.classLine = 3;
    CHECK(compare(EvtVariable::Class, 9));
    CHECK_FALSE(compare(EvtVariable::Class, 8));
    change(EvtVariable::Class, EventHost::Change::Set, 10); // promoted
    CHECK(character.classLine == 3);
    CHECK(character.tier == 1);

    CHECK_FALSE(compare(EvtVariable::Awards, 12));
    change(EvtVariable::Awards, EventHost::Change::Add, 12);
    CHECK(compare(EvtVariable::Awards, 12));
    change(EvtVariable::Awards, EventHost::Change::Subtract, 12);
    CHECK_FALSE(character.hasAward(12));

    CHECK(compare(EvtVariable::Speed, 20));
    CHECK_FALSE(compare(EvtVariable::Speed, 21));
    CHECK_FALSE(compare(EvtVariable::Accuracy, 1));

    character.skills.resize(8);
    const auto blaster = static_cast<EvtVariable>(63);
    CHECK_FALSE(compare(blaster, 1));
    change(blaster, EventHost::Change::Set, 1);
    CHECK(character.skills[7].level == 1);
    CHECK(character.skills[7].mastery == mm6r::rules::Mastery::Basic);
    CHECK(compare(blaster, 1));
    change(blaster, EventHost::Change::Set, 0x40);
    CHECK(character.skills[7].level == 1);
    CHECK(character.skills[7].mastery == mm6r::rules::Mastery::Expert);
    CHECK(compare(blaster, 0x41));

    change(EvtVariable::SkillPoints, EventHost::Change::Add, 20);
    CHECK(character.skillPoints == 20);
    CHECK(compare(EvtVariable::SkillPoints, 20));
    change(EvtVariable::SkillPoints, EventHost::Change::Subtract, 30);
    CHECK(character.skillPoints == 0);
}
