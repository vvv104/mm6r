#include "mm6r/game/turn_order.h"

#include <algorithm>
#include <tuple>
#include <utility>

namespace mm6r::game {

TurnOrder TurnOrder::begin(std::span<const Character> characters, std::span<const std::size_t> monsters,
                           const rules::TurnRules& rules, const rules::Random& random) {
    TurnOrder order;
    // The quickest to recover first, equals in the party's order.
    std::vector<Character> ranked(characters.begin(), characters.end());
    std::ranges::stable_sort(ranked, {}, &Character::recovery);
    for (std::size_t i = 0; i < ranked.size(); ++i) {
        const int waits = rules.characterStarts.empty()
                              ? 0
                              : rules.characterStarts[std::min(i, rules.characterStarts.size() - 1)];
        order.m_entries.push_back({.actor = {.kind = Actor::Kind::Character, .index = ranked[i].index},
                                   .waits = waits,
                                   .acting = 0});
    }
    for (const auto monster : monsters) {
        const auto roll = static_cast<int>(random(static_cast<std::size_t>(std::max(1, rules.monsterRoll))));
        const auto band = static_cast<std::size_t>(
            std::ranges::count_if(rules.monsterBelow, [roll](int below) { return roll >= below; }));
        const int waits = rules.monsterStarts.empty()
                              ? 0
                              : rules.monsterStarts[std::min(band, rules.monsterStarts.size() - 1)];
        order.m_entries.push_back(
            {.actor = {.kind = Actor::Kind::Monster, .index = monster}, .waits = waits, .acting = 0});
    }
    order.sort();
    return order;
}

std::optional<std::size_t> TurnOrder::character() const noexcept {
    if (!m_opening.empty()) {
        return m_opening.front();
    }
    // One due as the round's units run out takes its turn in the next
    // round's opening.
    // None while a monster's action plays out.
    const auto* first = head();
    if (m_left < 1 || first == nullptr || first->actor.kind != Actor::Kind::Character || first->waits > 0 ||
        std::ranges::any_of(m_entries, &Entry::playing)) {
        return std::nullopt;
    }
    return first->actor.index;
}

bool TurnOrder::actedInRound(std::size_t character) const {
    return std::ranges::find(m_acted, character) != m_acted.end();
}

std::vector<std::size_t> TurnOrder::monstersDue() const {
    std::vector<std::size_t> due;
    if (!m_opening.empty()) {
        return due;
    }
    for (const auto& entry : m_entries) {
        if (entry.waits > 0) {
            break;
        }
        if (entry.actor.kind == Actor::Kind::Character) {
            if (m_left >= 1) {
                break;
            }
            continue;
        }
        if (entry.acting < 1) {
            due.push_back(entry.actor.index);
        }
    }
    return due;
}

void TurnOrder::drop(const std::function<bool(const Actor&)>& out) {
    std::erase_if(m_entries, [&](const Entry& entry) { return out(entry.actor); });
    std::erase_if(m_opening,
                  [&](std::size_t index) { return out({.kind = Actor::Kind::Character, .index = index}); });
    sort();
}

void TurnOrder::advance() {
    sort();
    if (!m_opening.empty()) {
        return;
    }
    while (head() != nullptr && head()->waits >= 1 && m_left >= 1) {
        for (auto& entry : m_entries) {
            if (!entry.playing) {
                --entry.waits;
            }
        }
        --m_left;
    }
    sort();
}

void TurnOrder::acted(int cost, const rules::TurnRules& rules) {
    const auto who = character();
    if (!who) {
        return;
    }
    if (std::ranges::find(m_acted, *who) == m_acted.end()) {
        m_acted.push_back(*who);
    }
    if (!m_opening.empty()) {
        if (auto* entry = find({.kind = Actor::Kind::Character, .index = *who})) {
            entry->waits = std::max(cost, rules.leastTurn);
        }
        m_opening.erase(m_opening.begin());
        advance();
        return;
    }
    if (auto* entry = find({.kind = Actor::Kind::Character, .index = *who})) {
        entry->waits = std::max(cost, rules.leastTurn);
    }
    advance();
}

void TurnOrder::began(std::size_t monster, int length) {
    if (auto* entry = find({.kind = Actor::Kind::Monster, .index = monster})) {
        entry->acting = std::max(1, length);
        entry->playing = true;
    }
}

void TurnOrder::recovers(std::size_t monster, int recovery) {
    if (auto* playing = find({.kind = Actor::Kind::Monster, .index = monster})) {
        playing->playing = false;
    }
    // As the exe: those waiting no more behind a character whose turn it is
    // wait on until it has acted.
    for (auto& entry : m_entries) {
        if (entry.waits != 0) {
            continue;
        }
        if (entry.actor.kind == Actor::Kind::Character) {
            if (m_left >= 1) {
                return;
            }
            continue;
        }
        if (entry.actor.index == monster) {
            entry.waits = recovery;
            return;
        }
    }
}

bool TurnOrder::roundOver() const noexcept {
    return m_opening.empty() && m_left < 1 &&
           std::ranges::none_of(
               m_entries,
               [](const Entry& entry) {
                   return entry.actor.kind == Actor::Kind::Monster && entry.waits < 1;
               });
}

void TurnOrder::beginRound(std::span<const std::size_t> characters, std::span<const std::size_t> monsters,
                           const rules::TurnRules& rules) {
    for (const auto& [kind, joining, waits] :
         {std::tuple{Actor::Kind::Character, characters, rules.lateCharacter},
          std::tuple{Actor::Kind::Monster, monsters, rules.lateMonster}}) {
        for (const auto index : joining) {
            const Actor actor{.kind = kind, .index = index};
            if (find(actor) == nullptr) {
                m_entries.push_back({.actor = actor, .waits = waits, .acting = 0});
            }
        }
    }
    for (auto& entry : m_entries) {
        entry.acting = 0;
        if (entry.waits < 1) {
            entry.waits = rules.restart;
        }
    }
    ++m_rounds;
    m_left = rules.round;
    m_acted.clear();
    sort();
    m_opening.clear();
    for (const auto& entry : m_entries) {
        if (entry.actor.kind == Actor::Kind::Character) {
            m_opening.push_back(entry.actor.index);
        }
    }
    advance();
}

int TurnOrder::recoveryTicks(const Actor& actor, const rules::TurnRules& rules) const {
    const auto* entry = find(actor);
    if (entry == nullptr || entry->waits < 1) {
        return 0;
    }
    return static_cast<int>(static_cast<float>(entry->waits) * rules.ticksPerUnit);
}

void TurnOrder::sort() {
    std::ranges::stable_sort(m_entries, [](const Entry& a, const Entry& b) {
        if (a.waits != b.waits) {
            return a.waits < b.waits;
        }
        if (a.actor.kind != b.actor.kind) {
            return a.actor.kind == Actor::Kind::Character;
        }
        return a.actor.index < b.actor.index;
    });
}

const TurnOrder::Entry* TurnOrder::head() const {
    const auto found = std::ranges::find(m_entries, false, &Entry::playing);
    return found != m_entries.end() ? &*found : nullptr;
}

TurnOrder::Entry* TurnOrder::find(const Actor& actor) {
    const auto found = std::ranges::find(m_entries, actor, &Entry::actor);
    return found != m_entries.end() ? &*found : nullptr;
}

const TurnOrder::Entry* TurnOrder::find(const Actor& actor) const {
    const auto found = std::ranges::find(m_entries, actor, &Entry::actor);
    return found != m_entries.end() ? &*found : nullptr;
}

} // namespace mm6r::game
