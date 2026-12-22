#pragma once

#include "mm6r/rules/turns.h"

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace mm6r::game {

// The party's half of a round of the turn-based mode (08; the user's
// design, deviations W22): a round is rules.round units, the party's phase
// first, then the monsters' (World), each its own. In the party's phase
// each character able to act takes a turn whenever what it waits falls
// within the round, one after another with no pause, as often as its
// recovery lets it: an action costs what it would recover in the units of
// the queue (a character's recovery taken as it is, as the exe's), at least
// rules.leastTurn. What runs past the round is carried into the next.
class PartyTurns {
public:
    struct Entry {
        std::size_t character = 0;
        // When in the round it acts next, in units from the round's start.
        int waits = 0;
    };

    // Entering the mode (read from the exe): the characters able to act,
    // each with its recovery after a blow; ranked quickest first, equals in
    // the party's order, they wait rules.characterStarts in turn, all
    // within the first round.
    struct Character {
        std::size_t index = 0;
        int recovery = 0;
    };
    [[nodiscard]] static PartyTurns begin(std::span<const Character> characters,
                                          const rules::TurnRules& rules);

    // The queue, the soonest first, equals in the party's order.
    [[nodiscard]] const std::vector<Entry>& entries() const noexcept { return m_entries; }
    [[nodiscard]] int rounds() const noexcept { return m_rounds; }

    // The character whose turn it is: the first in the queue while it acts
    // within the round.
    [[nodiscard]] std::optional<std::size_t> character() const;
    // Whether the party's phase is over: none acts again within the round.
    [[nodiscard]] bool over() const { return !character(); }
    // Whether the character acts again within this round.
    [[nodiscard]] bool due(std::size_t character) const;
    // The character whose turn it is has acted at `cost` units: it acts
    // next that much later (at least rules.leastTurn).
    void acted(int cost, const rules::TurnRules& rules);
    // Takes out those `out` says can no more take turns (dead,
    // unconscious, stoned...).
    void drop(const std::function<bool(std::size_t)>& out);
    // A new round, once the monsters' phase is over: what each waits past
    // the round is carried in; the characters able to act that are not in
    // the queue join after rules.lateCharacter (read from the exe).
    void beginRound(std::span<const std::size_t> characters, const rules::TurnRules& rules);

    // What the character still waits for its next turn, in ticks of real
    // time (rules.ticksPerUnit a unit): on leaving the mode its recovery.
    [[nodiscard]] int recoveryTicks(std::size_t character, const rules::TurnRules& rules) const;

private:
    void sort();
    // The time of the round now: the next turn's, or the round's end.
    [[nodiscard]] int now() const;
    [[nodiscard]] const Entry* find(std::size_t character) const;

    std::vector<Entry> m_entries;
    int m_round = 0;
    int m_rounds = 0;
};

} // namespace mm6r::game
