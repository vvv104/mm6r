#pragma once

#include "mm6r/data/object_lists.h"
#include "mm6r/rules/monster_card.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <random>

namespace mm6r::app {

// The pose of the monster a card shows and how long into it (06, read from
// the exe): a monster of another kind begins fidgeting; when a pose's time
// is over the next begins at its start (rules::MonsterCardRules). Ticks are
// 1/128 s, eight to a unit of the sprites' frame times.
class MonsterMotion {
public:
    // How long an animation of a pose of the monster shown lasts, in ticks.
    using Length = std::function<int(data::MonsterPose)>;

    explicit MonsterMotion(rules::MonsterCardRules rules) : m_rules(std::move(rules)) {}

    // Shows monster kind `kind`: anew if it is not the kind shown.
    void show(std::uint32_t kind, std::mt19937& random);
    // Moves on by `ticks`; past a pose's time, the next.
    void advance(int ticks, const Length& length, std::mt19937& random);

    [[nodiscard]] data::MonsterPose pose() const noexcept { return m_pose; }
    [[nodiscard]] int ticks() const noexcept { return m_ticks; }

private:
    rules::MonsterCardRules m_rules;
    std::optional<std::uint32_t> m_kind;
    data::MonsterPose m_pose = data::MonsterPose::Fidget;
    int m_ticks = 0;
    int m_until = 0;
};

} // namespace mm6r::app
