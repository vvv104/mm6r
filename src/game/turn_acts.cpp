#include "mm6r/game/turn_acts.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <utility>

namespace mm6r::game {

namespace {

constexpr int kTurn = 2048;
constexpr float kUnitsPerRadian = 1024.0f / std::numbers::pi_v<float>;

int wayOf(Vec2 along) {
    return static_cast<int>(std::lround(std::atan2(along.y, along.x) * kUnitsPerRadian)) & (kTurn - 1);
}

void begin(MonsterAct& act, MonsterState state, std::int32_t length) {
    act.state = state;
    act.ticks = 0;
    act.length = length;
}

bool fidgets(const rules::MonsterActRules& rules, const rules::Random& random) {
    constexpr std::size_t kHundred = 100;
    return std::cmp_less(random(kHundred), rules.fidgetPercent);
}

bool fallen(const MonsterAct& act) {
    return act.state == MonsterState::Dying || act.state == MonsterState::Dead ||
           act.state == MonsterState::Removed;
}

} // namespace

std::optional<int> moveInTurns(MonsterAct& act, const Foe& foe, bool hostile, bool flees, bool shoots,
                               bool leftward, Vec2 toStart, float radius, float speed,
                               const rules::TurnRules& turns, const rules::MonsterActRules& rules,
                               const rules::Random& random) {
    if (fallen(act)) {
        return std::nullopt;
    }
    if (flees) {
        return flee(act, foe, speed, rules, random);
    }
    const int toward = wayOf(foe.offset);
    if (hostile && foe.distance < rules.meleeReach) {
        begin(act, MonsterState::Standing, turns.moveStep);
        return toward;
    }
    if (hostile && foe.distance < rules.attackReach) {
        if (shoots && foe.distance < rules.closeReach) {
            if (speed <= 0.0f) {
                begin(act, MonsterState::Standing, turns.moveStep);
                return toward;
            }
            // At a point as far beyond the party, a little aside of it.
            const float aside =
                static_cast<float>(toward + (leftward ? -rules.circleTurn : rules.circleTurn)) /
                kUnitsPerRadian;
            const Vec2 beyond =
                foe.offset + (Vec2(std::cos(aside), std::sin(aside)) * glm::length(foe.offset));
            begin(act, MonsterState::Pursuing, turns.moveStep);
            return wayOf(beyond);
        }
        begin(act, MonsterState::Pursuing, turns.moveStep);
        return toward;
    }
    return wander(act, toStart, radius, speed, rules, random);
}

std::optional<int> stopAtParty(MonsterAct& act, const Foe& foe, const rules::TurnRules& turns,
                               const rules::MonsterActRules& rules) {
    if ((act.state != MonsterState::Pursuing && act.state != MonsterState::Tethered) ||
        foe.distance >= rules.meleeReach) {
        return std::nullopt;
    }
    begin(act, MonsterState::Standing, turns.moveStep);
    return wayOf(foe.offset);
}

std::optional<int> actInTurns(MonsterAct& act, const Foe& foe, bool hostile, Attack attack, bool ranged,
                              std::int32_t strike, const rules::TurnRules& turns,
                              const rules::MonsterActRules& rules) {
    if (fallen(act)) {
        return std::nullopt;
    }
    const int toward = wayOf(foe.offset);
    if (hostile && foe.distance < rules.attackReach) {
        if (ranged) {
            begin(act,
                  attack == Attack::First    ? MonsterState::RangedAttack
                  : attack == Attack::Second ? MonsterState::SecondShot
                                             : MonsterState::Casting,
                  strike);
            return toward;
        }
        if (foe.distance < rules.meleeReach) {
            begin(act, MonsterState::MeleeAttack, strike);
            return toward;
        }
    }
    begin(act, MonsterState::Standing, turns.idle);
    return toward;
}

TurnActEnd endInTurns(MonsterAct& act, std::int32_t ticks, std::int32_t fidget, const rules::TurnRules& turns,
                      const rules::MonsterActRules& rules, const rules::Random& random) {
    TurnActEnd end;
    if (act.state == MonsterState::Dead || act.state == MonsterState::Removed) {
        return end;
    }
    act.ticks += ticks;
    if (act.ticks < act.length) {
        return end;
    }
    end.over = true;
    switch (act.state) {
    case MonsterState::Dying:
        begin(act, MonsterState::Dead, 0);
        return end;
    case MonsterState::MeleeAttack:
        end.struck = true;
        break;
    case MonsterState::RangedAttack:
    case MonsterState::SecondShot:
    case MonsterState::Casting:
        end.launched = true;
        break;
    case MonsterState::Stunned:
        break;
    default:
        if (fidgets(rules, random)) {
            begin(act, MonsterState::Fidgeting, fidget);
        } else {
            begin(act, MonsterState::Standing, turns.idle);
            end.faces = true;
        }
        return end;
    }
    const auto spread = static_cast<std::size_t>(std::max(1, turns.restSpread));
    begin(act, MonsterState::Standing, turns.rest + static_cast<std::int32_t>(random(spread)));
    end.faces = true;
    return end;
}

RoundWait finishForRound(MonsterAct& act, std::int32_t ticks, std::int32_t fidget,
                         const rules::TurnRules& turns, const rules::MonsterActRules& rules,
                         const rules::Random& random) {
    RoundWait wait;
    const bool playing = act.state == MonsterState::Dying || act.state == MonsterState::Stunned ||
                         act.state == MonsterState::MeleeAttack || act.state == MonsterState::RangedAttack ||
                         act.state == MonsterState::SecondShot || act.state == MonsterState::Casting;
    if (!playing) {
        return wait;
    }
    act.ticks += ticks;
    if (act.ticks < act.length) {
        wait.waits = true;
        return wait;
    }
    if (act.state == MonsterState::Dying) {
        begin(act, MonsterState::Dead, 0);
    } else if (act.state == MonsterState::Stunned) {
        wait.faces = standForTurns(act, fidget, /*mayFidget=*/true, turns, rules, random);
    }
    return wait;
}

bool standForTurns(MonsterAct& act, std::int32_t fidget, bool mayFidget, const rules::TurnRules& turns,
                   const rules::MonsterActRules& rules, const rules::Random& random) {
    if (fallen(act)) {
        return false;
    }
    if (mayFidget && fidgets(rules, random)) {
        begin(act, MonsterState::Fidgeting, fidget);
        return false;
    }
    begin(act, MonsterState::Standing, turns.moveStep);
    return true;
}

} // namespace mm6r::game
