#pragma once

#include "mm6r/game/event_vm.h"
#include "mm6r/rules/character.h"

#include <cstdint>
#include <optional>

namespace mm6r::game {

// What a character's variables of the events (data::EvtVariable) need
// besides the character: its full hit and spell points, the time and the
// year now, and how a hurt is taken (rules::harm with its endurance), and
// a hurt of a kind.
struct CharacterEventContext {
    int fullHitPoints = 0;
    int fullSpellPoints = 0;
    std::int64_t now = 0; // GameClock ticks
    std::function<void(rules::Character&, int)> hurt;
    // A hurt of a kind (DamagePlayer): its kind and amount, the resistance
    // and Luck taking from it (rules::resistedDamage) before it hurts.
    std::function<void(rules::Character&, int, int)> damage;
    int year = 0; // the game's year now, for the age
    // The statistics with all that raises them, by rules::Statistic.
    rules::Statistics statistics{};
};

// Whether `variable` names a value of a character (not the party's or the
// map's).
[[nodiscard]] bool characterVariable(std::uint8_t variable) noexcept;

// Compare on a character (read from the exe): the value at least `value`;
// a condition, a bit, full hit or spell points when so; the age bonus's
// variable the age (the year less the year of birth, and the bonus).
[[nodiscard]] bool compareCharacter(const rules::Character& character, std::uint8_t variable,
                                    std::int32_t value, const CharacterEventContext& context);

// Add, Subtract or Set on a character (read from the exe): the statistics,
// resistances, bonuses and level up to 255 with Add; the hit and spell
// points up to full with Add, Subtract hurting (hit points) or down to 0
// (spell points); Add and Set begin a condition now, Subtract ends it.
void changeCharacter(rules::Character& character, std::uint8_t variable, EventHost::Change how,
                     std::int32_t value, const CharacterEventContext& context);

// The name of the reaction (rules::reactionNamed) of a character an event
// changes `variable` of by `how` (read from the exe): "award" an award given
// or a quest bit taken, "questBit" a quest bit given, "baseValue" a base
// statistic or resistance, "bonus" a bonus of them; empty for none.
[[nodiscard]] std::string_view eventReaction(std::uint8_t variable, EventHost::Change how) noexcept;

} // namespace mm6r::game
