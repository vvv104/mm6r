#include "mm6r/game/turn_acts.h"

#include <doctest/doctest.h>

#include <cstddef>

using mm6r::game::MonsterAct;
using mm6r::game::MonsterState;

namespace {

mm6r::rules::TurnRules turns() {
    return {.moveStep = 32, .idle = 64, .rest = 256, .restSpread = 256};
}

mm6r::rules::MonsterActRules acts() {
    mm6r::rules::MonsterActRules rules;
    rules.fidgetPercent = 50;
    rules.pausePercent = 25;
    rules.pause = 128;
    rules.pauseSpread = 128;
    rules.turnSpread = 256;
    rules.walkTicks = 32;
    rules.meleeReach = 307.2f;
    rules.closeReach = 1024.0f;
    rules.attackReach = 5120.0f;
    rules.circleTurn = 16;
    return rules;
}

// Always rolls `value`.
mm6r::rules::Random always(std::size_t value) {
    return [value](std::size_t) { return value; };
}

} // namespace

TEST_CASE("endInTurns: a blow strikes, a shot flies, then the monster rests facing the party, as the exe") {
    MonsterAct act{.state = MonsterState::MeleeAttack, .ticks = 0, .length = 40};
    CHECK_FALSE(mm6r::game::endInTurns(act, 39, 64, turns(), acts(), always(10)).over);
    auto end = mm6r::game::endInTurns(act, 1, 64, turns(), acts(), always(10));
    CHECK(end.over);
    CHECK(end.struck);
    CHECK(end.faces);
    CHECK(act.state == MonsterState::Standing);
    CHECK(act.length == 256 + 10);
    act = {.state = MonsterState::Casting, .ticks = 0, .length = 10};
    end = mm6r::game::endInTurns(act, 10, 64, turns(), acts(), always(0));
    CHECK(end.launched);
    CHECK_FALSE(end.struck);
    // Anything else: it stands or fidgets.
    act = {.state = MonsterState::Standing, .ticks = 0, .length = 10};
    end = mm6r::game::endInTurns(act, 10, 70, turns(), acts(), always(0));
    CHECK(act.state == MonsterState::Fidgeting);
    CHECK(act.length == 70);
    CHECK_FALSE(end.faces);
    act = {.state = MonsterState::Standing, .ticks = 0, .length = 10};
    end = mm6r::game::endInTurns(act, 10, 70, turns(), acts(), always(50));
    CHECK(act.state == MonsterState::Standing);
    CHECK(act.length == 64);
    CHECK(end.faces);
    act = {.state = MonsterState::Dying, .ticks = 0, .length = 10};
    mm6r::game::endInTurns(act, 10, 70, turns(), acts(), always(50));
    CHECK(act.state == MonsterState::Dead);
}

TEST_CASE("standForTurns: stands facing the party, or fidgets; the fallen stay") {
    MonsterAct act;
    CHECK(mm6r::game::standForTurns(act, 70, true, turns(), acts(), always(50)));
    CHECK(act.length == 32);
    CHECK_FALSE(mm6r::game::standForTurns(act, 70, true, turns(), acts(), always(0)));
    CHECK(act.state == MonsterState::Fidgeting);
    CHECK(mm6r::game::standForTurns(act, 70, false, turns(), acts(), always(0)));
    act.state = MonsterState::Dead;
    CHECK_FALSE(mm6r::game::standForTurns(act, 70, false, turns(), acts(), always(0)));
    CHECK(act.state == MonsterState::Dead);
}
