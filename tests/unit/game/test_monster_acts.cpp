#include "mm6r/game/monster_acts.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <vector>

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
    MonsterAct dying{.state = MonsterState::Dying, .ticks = 0, .length = 40, .woken = false};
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
    MonsterAct removed{.state = MonsterState::Removed, .ticks = 0, .length = 0, .woken = false};
    CHECK_FALSE(actAway(removed, 1000, kRules, lengthOf, rolling(0)));
    CHECK(removed.state == MonsterState::Removed);
}

TEST_CASE("poseTicks runs walking on the map's time and the rest on the action's") {
    const MonsterAct walking{.state = MonsterState::Pursuing, .ticks = 5, .length = 100, .woken = false};
    CHECK(poseTicks(walking, 1000, 0, kRules) == 1000);
    CHECK(poseTicks(walking, 1000, 3, kRules) == 1096);
    const MonsterAct fidgeting{.state = MonsterState::Fidgeting, .ticks = 5, .length = 100, .woken = false};
    CHECK(poseTicks(fidgeting, 1000, 3, kRules) == 5);
}

namespace {

mm6r::rules::MonsterActRules movingRules() {
    auto rules = kRules;
    rules.nearMost = 2;
    rules.pausePercent = 25;
    rules.pause = 128;
    rules.pauseSpread = 128;
    rules.turnSpread = 256;
    rules.walkTicks = 32;
    rules.bump = 256;
    rules.fastest = 1000.0f;
    return rules;
}

// Rolls `values` in turn, the last again after.
mm6r::rules::Random rollingEach(std::vector<std::size_t> values) {
    auto next = std::make_shared<std::size_t>(0);
    return [values = std::move(values), next](std::size_t) {
        const auto value = values[std::min(*next, values.size() - 1)];
        ++*next;
        return value;
    };
}

} // namespace

TEST_CASE("nearMonsters picks the nearest below the reach, then those of the party's sector") {
    using mm6r::game::nearMonsters;
    const std::vector<std::optional<float>> distances{900.0f, std::nullopt, 100.0f, 6000.0f, 500.0f};
    CHECK(nearMonsters(distances, 5632.0f, {}, 30) == std::vector<std::size_t>{2, 4, 0});
    CHECK(nearMonsters(distances, 5632.0f, {}, 2) == std::vector<std::size_t>{2, 4});
    const std::vector<std::size_t> sector{3, 4};
    CHECK(nearMonsters(distances, 5632.0f, sector, 30) == std::vector<std::size_t>{2, 4, 0, 3});
    CHECK(nearMonsters(distances, 5632.0f, sector, 3) == std::vector<std::size_t>{2, 4, 0});
}

TEST_CASE("wander walks off towards the start, turned a little, or pauses where it faces") {
    using mm6r::game::wander;
    const auto rules = movingRules();
    MonsterAct act;
    // Rolls: 8 sixteenths of the radius, no pause (60 of 100), a turn of 128 of 256.
    const auto way = wander(act, {0.0f, 300.0f}, 1024.0f, 200.0f, rules, rollingEach({8, 60, 128}));
    REQUIRE(way.has_value());
    CHECK(*way == 512); // north, turned by 128 - 128
    CHECK(act.state == MonsterState::Tethered);
    CHECK(act.ticks == 0);
    CHECK(act.length == (300 + 512) * 32 / 200);

    // A pause: stands 128 ticks and a roll more, keeping its way.
    const auto paused = wander(act, {0.0f, 300.0f}, 1024.0f, 200.0f, rules, rollingEach({8, 0, 40}));
    CHECK_FALSE(paused.has_value());
    CHECK(act.state == MonsterState::Standing);
    CHECK(act.length == 168);

    // No radius: it only pauses.
    CHECK_FALSE(wander(act, {0.0f, 300.0f}, 0.0f, 200.0f, rules, rollingEach({8, 60, 0})).has_value());
    CHECK(act.state == MonsterState::Standing);
}

TEST_CASE("bump stops a monster to face what it walked into; pace is its speed while it walks") {
    const auto rules = movingRules();
    MonsterAct act{.state = MonsterState::Tethered, .ticks = 10, .length = 400, .woken = false};
    CHECK(mm6r::game::pace(act, 200.0f, rules) == doctest::Approx(200.0f));
    act.state = MonsterState::Pursuing;
    CHECK(mm6r::game::pace(act, 200.0f, rules) == doctest::Approx(400.0f));
    CHECK(mm6r::game::pace(act, 700.0f, rules) == doctest::Approx(1000.0f));
    mm6r::game::bump(act, rules);
    CHECK(act.state == MonsterState::Interacting);
    CHECK(act.ticks == 0);
    CHECK(act.length == 256);
    CHECK(mm6r::game::pace(act, 200.0f, rules) == doctest::Approx(0.0f));
}
