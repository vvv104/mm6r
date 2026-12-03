#include "mm6r/game/monster_acts.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <optional>

using mm6r::data::MonsterPose;
using mm6r::game::actAway;
using mm6r::game::MonsterAct;
using mm6r::game::MonsterState;
using mm6r::game::poseOf;
using mm6r::game::poseTicks;

namespace {

constexpr mm6r::rules::MonsterActRules kRules{.stand = 256, .fidgetPercent = 50, .walkOffset = 32};

// A fidget of 96 ticks, every other pose 40.
std::int32_t lengthOf(MonsterPose pose) {
    return pose == MonsterPose::Fidget ? 96 : 40;
}

// Always rolls `value`.
mm6r::rules::Random rolling(std::size_t value) {
    return [value](std::size_t) { return value; };
}

} // namespace

TEST_CASE("poseOf draws a monster in the pose of its state as the exe does") {
    CHECK(poseOf(MonsterState::Standing) == MonsterPose::Standing);
    CHECK(poseOf(MonsterState::Interacting) == MonsterPose::Standing);
    CHECK(poseOf(MonsterState::Tethered) == MonsterPose::Walking);
    CHECK(poseOf(MonsterState::Pursuing) == MonsterPose::Walking);
    CHECK(poseOf(MonsterState::Fleeing) == MonsterPose::Walking);
    CHECK(poseOf(MonsterState::MeleeAttack) == MonsterPose::MeleeAttack);
    CHECK(poseOf(MonsterState::RangedAttack) == MonsterPose::RangedAttack);
    CHECK(poseOf(MonsterState::FirstSpell) == MonsterPose::RangedAttack);
    CHECK(poseOf(MonsterState::SecondSpell) == MonsterPose::RangedAttack);
    CHECK(poseOf(MonsterState::Stunned) == MonsterPose::Hit);
    CHECK(poseOf(MonsterState::Dying) == MonsterPose::Dying);
    CHECK(poseOf(MonsterState::Summoned) == MonsterPose::Dying);
    CHECK(poseOf(MonsterState::Dead) == MonsterPose::Dead);
    CHECK(poseOf(MonsterState::Fidgeting) == MonsterPose::Fidget);
    CHECK_FALSE(poseOf(MonsterState::Removed).has_value());
}

TEST_CASE("actAway lets an action run its length, then stands or fidgets turned to the party") {
    MonsterAct act; // a monster just made: no action yet
    CHECK(actAway(act, 1, kRules, lengthOf, rolling(50)));
    CHECK(act.state == MonsterState::Standing);
    CHECK(act.ticks == 0);
    CHECK(act.length == 256);

    CHECK_FALSE(actAway(act, 255, kRules, lengthOf, rolling(0)));
    CHECK(act.ticks == 255);
    CHECK(act.state == MonsterState::Standing);
    // Its length reached: fidgets half the time, as long as the fidget lasts.
    CHECK(actAway(act, 1, kRules, lengthOf, rolling(49)));
    CHECK(act.state == MonsterState::Fidgeting);
    CHECK(act.ticks == 0);
    CHECK(act.length == 96);
}

TEST_CASE("actAway makes the dying dead and leaves the dead and the removed") {
    MonsterAct dying{.state = MonsterState::Dying, .ticks = 0, .length = 40};
    CHECK_FALSE(actAway(dying, 39, kRules, lengthOf, rolling(0)));
    CHECK(dying.state == MonsterState::Dying);
    CHECK_FALSE(actAway(dying, 1, kRules, lengthOf, rolling(0)));
    CHECK(dying.state == MonsterState::Dead);
    CHECK(dying.ticks == 0);
    CHECK(dying.length == 0);

    MonsterAct dead = dying;
    CHECK_FALSE(actAway(dead, 1000, kRules, lengthOf, rolling(0)));
    CHECK(dead.state == MonsterState::Dead);
    CHECK(dead.ticks == 0);
    MonsterAct removed{.state = MonsterState::Removed, .ticks = 0, .length = 0};
    CHECK_FALSE(actAway(removed, 1000, kRules, lengthOf, rolling(0)));
    CHECK(removed.state == MonsterState::Removed);
}

TEST_CASE("poseTicks runs walking on the map's time and the rest on the action's") {
    const MonsterAct walking{.state = MonsterState::Pursuing, .ticks = 5, .length = 100};
    CHECK(poseTicks(walking, 1000, 0, kRules) == 1000);
    CHECK(poseTicks(walking, 1000, 3, kRules) == 1096);
    const MonsterAct fidgeting{.state = MonsterState::Fidgeting, .ticks = 5, .length = 100};
    CHECK(poseTicks(fidgeting, 1000, 3, kRules) == 5);
}
