#include "mm6r/game/monster_acts.h"

#include <utility>

namespace mm6r::game {

std::optional<data::MonsterPose> poseOf(MonsterState state) noexcept {
    using data::MonsterPose;
    switch (state) {
    case MonsterState::Standing:
    case MonsterState::Interacting:
        return MonsterPose::Standing;
    case MonsterState::Tethered:
    case MonsterState::Pursuing:
    case MonsterState::Fleeing:
        return MonsterPose::Walking;
    case MonsterState::MeleeAttack:
        return MonsterPose::MeleeAttack;
    case MonsterState::RangedAttack:
    case MonsterState::FirstSpell:
    case MonsterState::SecondSpell:
        return MonsterPose::RangedAttack;
    case MonsterState::Stunned:
        return MonsterPose::Hit;
    case MonsterState::Dying:
    case MonsterState::Summoned:
        return MonsterPose::Dying;
    case MonsterState::Dead:
        return MonsterPose::Dead;
    case MonsterState::Fidgeting:
        return MonsterPose::Fidget;
    case MonsterState::Removed:
        break;
    }
    return std::nullopt;
}

bool actAway(MonsterAct& act, std::int32_t ticks, const rules::MonsterActRules& rules,
             const PoseLength& length, const rules::Random& random) {
    if (act.state == MonsterState::Dead || act.state == MonsterState::Removed) {
        return false;
    }
    act.ticks += ticks;
    if (act.ticks < act.length) {
        return false;
    }
    act.ticks = 0;
    if (act.state == MonsterState::Dying) {
        act.state = MonsterState::Dead;
        act.length = 0;
        return false;
    }
    constexpr std::size_t kHundred = 100;
    if (std::cmp_less(random(kHundred), rules.fidgetPercent)) {
        act.state = MonsterState::Fidgeting;
        act.length = length(data::MonsterPose::Fidget);
    } else {
        act.state = MonsterState::Standing;
        act.length = rules.stand;
    }
    return true;
}

std::int64_t poseTicks(const MonsterAct& act, std::int64_t mapTicks, std::size_t index,
                       const rules::MonsterActRules& rules) noexcept {
    if (poseOf(act.state) == data::MonsterPose::Walking) {
        return mapTicks + (static_cast<std::int64_t>(index) * rules.walkOffset);
    }
    return act.ticks;
}

} // namespace mm6r::game
