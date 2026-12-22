#include "mm6r/game/turn_acts.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace mm6r::game {

namespace {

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
