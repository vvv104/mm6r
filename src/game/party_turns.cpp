#include "mm6r/game/party_turns.h"

#include <algorithm>

namespace mm6r::game {

PartyTurns PartyTurns::begin(std::span<const Character> characters, const rules::TurnRules& rules) {
    PartyTurns turns;
    // The quickest to recover first, equals in the party's order.
    std::vector<Character> ranked(characters.begin(), characters.end());
    std::ranges::stable_sort(ranked, {}, &Character::recovery);
    for (std::size_t i = 0; i < ranked.size(); ++i) {
        const int waits = rules.characterStarts.empty()
                              ? 0
                              : rules.characterStarts[std::min(i, rules.characterStarts.size() - 1)];
        turns.m_entries.push_back({.character = ranked[i].index, .waits = waits});
    }
    turns.m_round = rules.round;
    turns.m_rounds = 1;
    turns.sort();
    return turns;
}

std::optional<std::size_t> PartyTurns::character() const {
    if (m_entries.empty() || m_entries.front().waits >= m_round) {
        return std::nullopt;
    }
    return m_entries.front().character;
}

bool PartyTurns::due(std::size_t character) const {
    const auto* entry = find(character);
    return entry != nullptr && entry->waits < m_round;
}

void PartyTurns::acted(int cost, const rules::TurnRules& rules) {
    if (!character()) {
        return;
    }
    auto& entry = m_entries.front();
    entry.waits += std::max(cost, rules.leastTurn);
    sort();
}

void PartyTurns::drop(const std::function<bool(std::size_t)>& out) {
    std::erase_if(m_entries, [&](const Entry& entry) { return out(entry.character); });
}

void PartyTurns::beginRound(std::span<const std::size_t> characters, const rules::TurnRules& rules) {
    for (auto& entry : m_entries) {
        entry.waits = std::max(0, entry.waits - m_round);
    }
    for (const auto index : characters) {
        if (find(index) == nullptr) {
            m_entries.push_back({.character = index, .waits = rules.lateCharacter});
        }
    }
    m_round = rules.round;
    ++m_rounds;
    sort();
}

int PartyTurns::recoveryTicks(std::size_t character, const rules::TurnRules& rules) const {
    const auto* entry = find(character);
    if (entry == nullptr) {
        return 0;
    }
    const int left = std::max(0, entry->waits - now());
    return static_cast<int>(static_cast<float>(left) * rules.ticksPerUnit);
}

void PartyTurns::sort() {
    std::ranges::stable_sort(m_entries, [](const Entry& a, const Entry& b) {
        return a.waits != b.waits ? a.waits < b.waits : a.character < b.character;
    });
}

int PartyTurns::now() const {
    return m_entries.empty() ? m_round : std::min(m_round, m_entries.front().waits);
}

const PartyTurns::Entry* PartyTurns::find(std::size_t character) const {
    const auto found = std::ranges::find(m_entries, character, &Entry::character);
    return found != m_entries.end() ? &*found : nullptr;
}

} // namespace mm6r::game
