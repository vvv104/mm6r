#pragma once

#include "mm6r/rules/random.h"
#include "mm6r/rules/turns.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace mm6r::game {

// One who takes turns: a character of the party or a monster of the map,
// by its index.
struct Actor {
    enum class Kind : std::uint8_t { Character, Monster };
    Kind kind = Kind::Character;
    std::size_t index = 0;

    friend bool operator==(const Actor&, const Actor&) = default;
};

// The queue of the turn-based mode (08, read from the exe: the table at
// 0x4c7df0, FUN_00405810, FUN_00404bb0, FUN_00406770, FUN_00406840,
// FUN_00406210, FUN_00406940): who waits how long, the units of the round
// left and the rounds begun. Time passes in units: each takes one off what
// everyone waits and off the round, until the first in the queue waits no
// more. A monster acts once a round; a character as often as its turns come.
class TurnOrder {
public:
    struct Entry {
        Actor actor;
        int waits = 0;
        // A monster's action this round, its length in ticks (0: it has not
        // acted; an action of no length counts as 1).
        int acting = 0;
    };

    // Entering the mode: the characters able to act, each with its recovery
    // after a blow, and the monsters taking part.
    struct Character {
        std::size_t index = 0;
        int recovery = 0;
    };
    [[nodiscard]] static TurnOrder begin(std::span<const Character> characters,
                                         std::span<const std::size_t> monsters, const rules::TurnRules& rules,
                                         const rules::Random& random);

    // The queue, the soonest first: who waits less; of equals a character
    // before a monster, then the lower index.
    [[nodiscard]] const std::vector<Entry>& entries() const noexcept { return m_entries; }
    [[nodiscard]] int left() const noexcept { return m_left; }
    [[nodiscard]] int rounds() const noexcept { return m_rounds; }

    // The character whose turn it is: the first in the queue if it is a
    // character waiting no more.
    [[nodiscard]] std::optional<std::size_t> character() const noexcept;
    // The monsters at the head of the queue that wait no more and have not
    // acted this round, in order, up to the first character or one waiting.
    [[nodiscard]] std::vector<std::size_t> monstersDue() const;

    // Takes out those `out` says can no more take turns (dead, unconscious,
    // stoned...), and sorts the queue.
    void drop(const std::function<bool(const Actor&)>& out);
    // Lets time pass until the first waits no more or the round is over.
    void advance();
    // The character whose turn it is has acted at `cost` (at least
    // rules.leastTurn): it waits that, and time passes on.
    void acted(int cost, const rules::TurnRules& rules);
    // A monster has begun an action of `length` ticks.
    void began(std::size_t monster, int length);
    // A monster that acted and stands again waits `recovery`; only one that
    // waits no more.
    void recovers(std::size_t monster, int recovery);
    // Whether the round is over: no units left and none due.
    [[nodiscard]] bool roundOver() const noexcept;
    // A new round: the characters and monsters able to take part that are
    // not in the queue join it; no monster has acted.
    void beginRound(std::span<const std::size_t> characters, std::span<const std::size_t> monsters,
                    const rules::TurnRules& rules);

    // Leaving the mode: what an actor still waits, in ticks of real time.
    [[nodiscard]] int recoveryTicks(const Actor& actor, const rules::TurnRules& rules) const;

private:
    void sort();
    [[nodiscard]] Entry* find(const Actor& actor);
    [[nodiscard]] const Entry* find(const Actor& actor) const;

    std::vector<Entry> m_entries;
    int m_left = 0;
    int m_rounds = 0;
};

} // namespace mm6r::game
