#include "mm6r/game/turn_acts.h"

#include <doctest/doctest.h>

#include <cstddef>

using mm6r::Vec2;
using mm6r::game::Attack;
using mm6r::game::Foe;
using mm6r::game::MonsterAct;
using mm6r::game::MonsterState;

namespace {

mm6r::rules::TurnRules turns() {
    return {
        .moveTicks = 64, .movePace = 5.0f / 3.0f, .moveStep = 32, .idle = 64, .rest = 256, .restSpread = 256};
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

// The party `distance` to the east.
Foe east(float distance) {
    return {.offset = Vec2(distance + 30.0f, 0.0f), .distance = distance, .seen = true};
}

} // namespace

TEST_CASE("moveInTurns: a hostile monster stands at hand, goes at the party nearer than 5120, as the exe") {
    MonsterAct act;
    CHECK(mm6r::game::moveInTurns(act, east(100.0f), true, false, false, false, {}, 1024.0f, 200.0f, turns(),
                                  acts(), always(0)) == 0);
    CHECK(act.state == MonsterState::Standing);
    CHECK(act.length == 32);
    CHECK(mm6r::game::moveInTurns(act, east(3000.0f), true, false, false, false, {}, 1024.0f, 200.0f, turns(),
                                  acts(), always(0)) == 0);
    CHECK(act.state == MonsterState::Pursuing);
    CHECK(act.length == 32);
    // One that shoots, near, circles the party: aside of it.
    const auto aside = mm6r::game::moveInTurns(act, east(500.0f), true, false, true, false, {}, 1024.0f,
                                               200.0f, turns(), acts(), always(0));
    CHECK(act.state == MonsterState::Pursuing);
    REQUIRE(aside);
    CHECK(*aside != 0);
    CHECK((*aside < 16 || *aside > 2048 - 16));
    // Farther, or peaceful: it wanders as in real time (a roll below 25: a pause).
    mm6r::game::moveInTurns(act, east(6000.0f), true, false, false, false, {}, 1024.0f, 200.0f, turns(),
                            acts(), always(0));
    CHECK(act.state == MonsterState::Standing);
    CHECK(act.length == 128);
    mm6r::game::moveInTurns(act, east(100.0f), false, false, false, false, Vec2(500.0f, 0.0f), 1024.0f,
                            200.0f, turns(), acts(), always(50));
    CHECK(act.state == MonsterState::Tethered);
}

TEST_CASE("moveInTurns: one that flees runs from the party as in real time") {
    MonsterAct act;
    auto rules = acts();
    rules.fleeMost = 256;
    rules.fleeTurn = 512;
    rules.fleeTurnSpread = 1024;
    CHECK(mm6r::game::moveInTurns(act, east(100.0f), true, true, false, false, {}, 1024.0f, 200.0f, turns(),
                                  rules, always(300)) == 812);
    CHECK(act.state == MonsterState::Fleeing);
    CHECK(act.length == 64); // 100 at 200 a second
}

TEST_CASE("stopAtParty: one walking that comes at hand stands facing the party") {
    MonsterAct act{.state = MonsterState::Pursuing, .ticks = 5, .length = 32};
    CHECK_FALSE(mm6r::game::stopAtParty(act, east(400.0f), turns(), acts()));
    CHECK(mm6r::game::stopAtParty(act, east(300.0f), turns(), acts()) == 0);
    CHECK(act.state == MonsterState::Standing);
    CHECK(act.length == 32);
    CHECK(act.ticks == 0);
}

TEST_CASE(
    "actInTurns: a hostile monster shoots from afar, strikes at hand, else stands its turn, as the exe") {
    MonsterAct act;
    CHECK(mm6r::game::actInTurns(act, east(4000.0f), true, Attack::Spell, true, 50, turns(), acts()) == 0);
    CHECK(act.state == MonsterState::Casting);
    CHECK(act.length == 50);
    mm6r::game::actInTurns(act, east(4000.0f), true, Attack::Second, true, 50, turns(), acts());
    CHECK(act.state == MonsterState::SecondShot);
    mm6r::game::actInTurns(act, east(200.0f), true, Attack::First, false, 40, turns(), acts());
    CHECK(act.state == MonsterState::MeleeAttack);
    CHECK(act.length == 40);
    for (const bool hostile : {true, false}) {
        mm6r::game::actInTurns(act, east(hostile ? 400.0f : 200.0f), hostile, Attack::First, false, 40,
                               turns(), acts());
        CHECK(act.state == MonsterState::Standing);
        CHECK(act.length == 64);
    }
    // Too far for any attack.
    mm6r::game::actInTurns(act, east(6000.0f), true, Attack::First, true, 40, turns(), acts());
    CHECK(act.state == MonsterState::Standing);
}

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

TEST_CASE("finishForRound: the round waits for a flinch to play out") {
    MonsterAct act{.state = MonsterState::Stunned, .ticks = 0, .length = 20};
    CHECK(mm6r::game::finishForRound(act, 10, 64, turns(), acts(), always(50)).waits);
    const auto wait = mm6r::game::finishForRound(act, 10, 64, turns(), acts(), always(50));
    CHECK_FALSE(wait.waits);
    CHECK(wait.faces);
    CHECK(act.state == MonsterState::Standing);
    CHECK(act.length == 32);
    MonsterAct standing{.state = MonsterState::Standing, .ticks = 0, .length = 20};
    CHECK_FALSE(mm6r::game::finishForRound(standing, 1, 64, turns(), acts(), always(50)).waits);
    CHECK(standing.ticks == 0);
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
