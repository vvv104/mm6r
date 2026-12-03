#include "mm6r/game/monster_acts.h"

#include <algorithm>
#include <cmath>
#include <numbers>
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

std::vector<std::size_t> nearMonsters(std::span<const std::optional<float>> distances, float reach,
                                      std::span<const std::size_t> also, std::size_t most) {
    std::vector<std::size_t> near;
    for (std::size_t i = 0; i < distances.size(); ++i) {
        if (distances[i] && *distances[i] < reach) {
            near.push_back(i);
        }
    }
    std::ranges::stable_sort(near, {}, [distances](std::size_t i) { return *distances[i]; });
    if (near.size() > most) {
        near.resize(most);
    }
    for (const auto i : also) {
        if (near.size() >= most) {
            break;
        }
        if (std::ranges::find(near, i) == near.end()) {
            near.push_back(i);
        }
    }
    return near;
}

std::optional<int> wander(MonsterAct& act, Vec2 toStart, float radius, float speed,
                          const rules::MonsterActRules& rules, const rules::Random& random) {
    // The exe's distance: the longer side and half the shorter.
    const float across = std::abs(toStart.x);
    const float along = std::abs(toStart.y);
    const auto away = static_cast<std::int32_t>(std::max(across, along) + (std::min(across, along) / 2.0f));
    constexpr std::size_t kSixteenths = 16;
    const auto further = static_cast<std::int32_t>(radius * static_cast<float>(random(kSixteenths)) / 16.0f);
    act.ticks = 0;
    constexpr std::size_t kHundred = 100;
    if (radius <= 0.0f || std::cmp_less(random(kHundred), rules.pausePercent)) {
        act.state = MonsterState::Standing;
        act.length =
            rules.pause + static_cast<std::int32_t>(random(static_cast<std::size_t>(rules.pauseSpread)));
        return std::nullopt;
    }
    constexpr int kTurn = 2048;
    constexpr float kUnitsPerRadian = 1024.0f / std::numbers::pi_v<float>;
    const auto toward = static_cast<int>(std::lround(std::atan2(toStart.y, toStart.x) * kUnitsPerRadian));
    const auto turn =
        static_cast<int>(random(static_cast<std::size_t>(rules.turnSpread))) - (rules.turnSpread / 2);
    act.state = MonsterState::Tethered;
    act.length =
        speed > 0.0f
            ? static_cast<std::int32_t>(static_cast<float>((away + further) * rules.walkTicks) / speed)
            : 0;
    return (toward + turn) & (kTurn - 1);
}

void bump(MonsterAct& act, const rules::MonsterActRules& rules) noexcept {
    act.state = MonsterState::Interacting;
    act.ticks = 0;
    act.length = rules.bump;
}

float pace(const MonsterAct& act, float speed, const rules::MonsterActRules& rules) noexcept {
    if (poseOf(act.state) != data::MonsterPose::Walking) {
        return 0.0f;
    }
    const bool fast = act.state == MonsterState::Pursuing || act.state == MonsterState::Fleeing;
    return std::min(fast ? speed * 2.0f : speed, rules.fastest);
}

std::int64_t poseTicks(const MonsterAct& act, std::int64_t mapTicks, std::size_t index,
                       const rules::MonsterActRules& rules) noexcept {
    if (poseOf(act.state) == data::MonsterPose::Walking) {
        return mapTicks + (static_cast<std::int64_t>(index) * rules.walkOffset);
    }
    return act.ticks;
}

} // namespace mm6r::game
