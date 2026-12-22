#include "mm6r/game/monster_acts.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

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

const mm6r::rules::MonsterActRules kRules{.stand = 256, .fidgetPercent = 50, .walkOffset = 32};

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
    CHECK(poseOf(MonsterState::SecondShot) == MonsterPose::RangedAttack);
    CHECK(poseOf(MonsterState::Casting) == MonsterPose::RangedAttack);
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
    rules.hostile = 4;
    rules.anger = {0.0f, 307.2f, 1024.0f, 2560.0f};
    rules.meleeReach = 307.2f;
    rules.closeReach = 1024.0f;
    rules.attackReach = 5120.0f;
    rules.chaseNear = 32;
    rules.chaseFar = 128;
    rules.chaseLong = 256;
    rules.chaseTurn = 256;
    rules.circleTurn = 16;
    rules.circleTicks = 128;
    rules.blindTicks = 64;
    rules.recoveryScale = 2.0f;
    rules.faceSpread = 256;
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

TEST_CASE("angered makes a monster hostile when the party comes within the reach of its hostility") {
    using mm6r::game::angered;
    const auto rules = movingRules();
    CHECK(angered(1, 300.0f, rules) == 4);
    CHECK(angered(1, 400.0f, rules) == 1);
    CHECK(angered(2, 1000.0f, rules) == 4);
    CHECK(angered(3, 2000.0f, rules) == 4);
    CHECK(angered(3, 3000.0f, rules) == 3);
    CHECK(angered(0, 10.0f, rules) == 0); // peaceful stays so
    CHECK(angered(4, 9000.0f, rules) == 4);
    // In the turn-based mode 2 and 3 stay, as the exe.
    CHECK(angered(1, 300.0f, rules, true) == 4);
    CHECK(angered(2, 300.0f, rules, true) == 2);
    CHECK(angered(3, 300.0f, rules, true) == 3);
}

TEST_CASE(
    "readyToStrike: a recovered hostile monster at hand acts at once if standing, walking or fidgeting") {
    using mm6r::game::readyToStrike;
    const auto rules = movingRules();
    MonsterAct act{.state = MonsterState::Pursuing, .ticks = 0, .length = 100, .woken = true, .recovery = 0};
    CHECK(readyToStrike(act, 200.0f, rules));
    CHECK_FALSE(readyToStrike(act, 400.0f, rules));
    act.recovery = 5;
    CHECK_FALSE(readyToStrike(act, 200.0f, rules));
    act = {.state = MonsterState::MeleeAttack, .ticks = 0, .length = 100, .woken = true, .recovery = 0};
    CHECK_FALSE(readyToStrike(act, 200.0f, rules));
}

TEST_CASE("chooseAttack takes the spell, then the second attack, by their percents") {
    using mm6r::game::Attack;
    using mm6r::game::chooseAttack;
    CHECK(chooseAttack(30, 50, rollingEach({10})) == Attack::Spell);
    CHECK(chooseAttack(30, 50, rollingEach({40, 40})) == Attack::Second);
    CHECK(chooseAttack(30, 50, rollingEach({40, 60})) == Attack::First);
    CHECK(chooseAttack(0, 0, rollingEach({0})) == Attack::First);
}

TEST_CASE("missileOf finds what an attack flies in its own list, and a spell by its first word") {
    using mm6r::game::Attack;
    using mm6r::game::missileOf;
    mm6r::rules::MissileRules rules;
    rules.first = {{"ARROW", 500}, {"POIS", 550}, {"ENER", 560}};
    rules.second = {{"FIREAR", 510}, {"POISON", 550}, {"ENER", 560}};
    rules.swaps = {{.kinds = {148}, .from = 560, .to = 590}};
    rules.spellWords = {{"FIRE", 4}, {"BLESS", 46}};
    rules.spellObjects = {{4, 1030}};
    mm6r::data::MonsterKind kind;
    kind.attack.missile = "Arrow";
    kind.secondAttack.missile = "Pois";
    kind.spell = "Fire Bolt";
    CHECK(missileOf(Attack::First, kind, 10, rules) == 500);
    // The second attack's list has no "POIS": the monster bites.
    CHECK_FALSE(missileOf(Attack::Second, kind, 10, rules).has_value());
    CHECK(missileOf(Attack::Spell, kind, 10, rules) == 1030);
    kind.secondAttack.missile = "FireAr";
    CHECK(missileOf(Attack::Second, kind, 10, rules) == 510);
    kind.attack.missile = "0";
    CHECK_FALSE(missileOf(Attack::First, kind, 10, rules).has_value());
    kind.attack.missile = "Ener";
    CHECK(missileOf(Attack::First, kind, 10, rules) == 560);
    CHECK(missileOf(Attack::First, kind, 148, rules) == 590);
    // A spell that flies nothing.
    kind.spell = "Bless";
    CHECK_FALSE(missileOf(Attack::Spell, kind, 10, rules).has_value());
}

TEST_CASE("fight brings a monster that fights hand to hand at the party, then strikes and waits") {
    using mm6r::game::Attack;
    using mm6r::game::fight;
    const auto rules = movingRules();
    const mm6r::game::Fighter fighter{
        .speed = 200.0f, .recovery = 100, .ranged = false, .strike = 40, .leftward = false};
    MonsterAct act;

    // Near: straight at it (north), for its time to get there, at most 32 ticks.
    const mm6r::game::Foe near{.offset = {0.0f, 600.0f}, .distance = 500.0f, .seen = true};
    CHECK(fight(act, near, Attack::First, fighter, rules, rollingEach({0})) == 512);
    CHECK(act.state == MonsterState::Pursuing);
    CHECK(act.length == 32);

    // Far: zigzags, a quarter turn of 256 one way or the other, at most 128 ticks.
    const mm6r::game::Foe far{.offset = {0.0f, 3100.0f}, .distance = 3000.0f, .seen = true};
    CHECK(fight(act, far, Attack::First, fighter, rules, rollingEach({1})) == 768);
    CHECK(act.length == 128);
    CHECK(fight(act, far, Attack::First, fighter, rules, rollingEach({0})) == 256);
    // With its second attack the time is 256 and a roll below it.
    CHECK(fight(act, far, Attack::Second, fighter, rules, rollingEach({10, 0})) == 256);
    CHECK(act.length == 266);

    // At hand: strikes for its pose, then cannot for 100 x 2 ticks.
    const mm6r::game::Foe close{.offset = {-100.0f, 0.0f}, .distance = 60.0f, .seen = true};
    CHECK(fight(act, close, Attack::First, fighter, rules, rollingEach({0})) == 1024);
    CHECK(act.state == MonsterState::MeleeAttack);
    CHECK(act.length == 40);
    CHECK(act.recovery == 200);
    // Still recovering: stands facing it as long again.
    act.recovery = 50;
    CHECK(fight(act, close, Attack::First, fighter, rules, rollingEach({0})) == 1024);
    CHECK(act.state == MonsterState::Standing);
    CHECK(act.length == 100);

    // Unseen at hand: circles a while instead.
    act.recovery = 0;
    const mm6r::game::Foe hidden{.offset = {-100.0f, 0.0f}, .distance = 60.0f, .seen = false};
    CHECK(fight(act, hidden, Attack::First, fighter, rules, rollingEach({0})).has_value());
    CHECK(act.state == MonsterState::Standing);
    CHECK(act.length == 64);
    CHECK(act.recovery == 0);
}

TEST_CASE("fight has a monster that shoots shoot, then circle the party while it recovers") {
    using mm6r::game::Attack;
    using mm6r::game::fight;
    const auto rules = movingRules();
    const mm6r::game::Fighter archer{
        .speed = 200.0f, .recovery = 100, .ranged = true, .strike = 48, .leftward = false};
    MonsterAct act;
    const mm6r::game::Foe far{.offset = {1000.0f, 0.0f}, .distance = 960.0f, .seen = true};
    CHECK(fight(act, far, Attack::First, archer, rules, rollingEach({0})) == 0);
    CHECK(act.state == MonsterState::RangedAttack);
    CHECK(act.length == 48);
    CHECK(act.recovery == 200);
    CHECK(fight(act, far, Attack::Second, archer, rules, rollingEach({0})).has_value());
    CHECK(act.state == MonsterState::Pursuing); // recovering: circles
    act.recovery = 0;
    CHECK(fight(act, far, Attack::Second, archer, rules, rollingEach({0})) == 0);
    CHECK(act.state == MonsterState::SecondShot);
    act.recovery = 0;
    CHECK(fight(act, far, Attack::Spell, archer, rules, rollingEach({0})) == 0);
    CHECK(act.state == MonsterState::Casting);

    // Recovering, it walks round the party: towards a point beyond it, 16 aside.
    act.recovery = 30;
    const auto way = fight(act, far, Attack::First, archer, rules, rollingEach({0}));
    REQUIRE(way.has_value());
    CHECK(*way > 0);
    CHECK(*way < 16);
    CHECK(act.state == MonsterState::Pursuing);
    CHECK(act.length == 60);
    const mm6r::game::Fighter other{
        .speed = 200.0f, .recovery = 100, .ranged = true, .strike = 48, .leftward = true};
    const auto back = fight(act, far, Attack::First, other, rules, rollingEach({0}));
    REQUIRE(back.has_value());
    CHECK(*back > 2048 - 16);
}

TEST_CASE("fight in turns dodges nothing: one hand to hand comes straight on, one that shoots stands") {
    using mm6r::game::Attack;
    using mm6r::game::fight;
    const auto rules = movingRules();
    constexpr bool kInTurns = true;
    const mm6r::game::Fighter fighter{
        .speed = 200.0f, .recovery = 100, .ranged = false, .strike = 40, .leftward = false};
    MonsterAct act;
    // Far: straight at it (north), not a zigzag, at most 128 ticks.
    const mm6r::game::Foe far{.offset = {0.0f, 3100.0f}, .distance = 3000.0f, .seen = true};
    CHECK(fight(act, far, Attack::First, fighter, rules, rollingEach({1}), kInTurns) == 512);
    CHECK(act.state == MonsterState::Pursuing);
    CHECK(act.length == 128);
    CHECK(fight(act, far, Attack::Second, fighter, rules, rollingEach({10, 0}), kInTurns) == 512);

    // One that shoots, recovering: stands facing the party (east) for its recovery.
    const mm6r::game::Fighter archer{
        .speed = 200.0f, .recovery = 100, .ranged = true, .strike = 48, .leftward = false};
    const mm6r::game::Foe aside{.offset = {1000.0f, 0.0f}, .distance = 960.0f, .seen = true};
    act.recovery = 30;
    CHECK(fight(act, aside, Attack::First, archer, rules, rollingEach({0}), kInTurns) == 0);
    CHECK(act.state == MonsterState::Standing);
    CHECK(act.length == 60);
    act.recovery = 0;
    CHECK(fight(act, aside, Attack::First, archer, rules, rollingEach({0}), kInTurns) == 0);
    CHECK(act.state == MonsterState::RangedAttack);
}

TEST_CASE(
    "shoveOn: one coming at the party shoves one nearer it on, going a part of its way (the user's design)") {
    using mm6r::Vec2;
    using mm6r::Vec3;
    // The party at the origin; the other stands at 100, the walker from 170 to 150.
    const std::vector<mm6r::game::Body> nearer{{.at = Vec3(100.0f, 0.0f, 0.0f), .radius = 30.0f}};
    const auto shove = mm6r::game::shoveOn(Vec3(170.0f, 0.0f, 0.0f), Vec3(150.0f, 0.0f, 0.0f), 40.0f, nearer,
                                           Vec2(0.0f), 0.25f);
    REQUIRE(shove);
    CHECK(shove->to.x == doctest::Approx(165.0f));
    REQUIRE(shove->others.size() == 1);
    CHECK(shove->others[0].x == doctest::Approx(95.0f)); // touching: 165 - 70
    CHECK(shove->others[0].y == doctest::Approx(0.0f));
    // Aside of the way, it is shoved aside too.
    const std::vector<mm6r::game::Body> aside{{.at = Vec3(130.0f, 30.0f, 0.0f), .radius = 30.0f}};
    const auto side = mm6r::game::shoveOn(Vec3(170.0f, 0.0f, 0.0f), Vec3(150.0f, 0.0f, 0.0f), 40.0f, aside,
                                          Vec2(0.0f), 0.25f);
    REQUIRE(side);
    CHECK(side->others[0].y > 30.0f);
    CHECK(glm::length(Vec2(side->others[0]) - Vec2(side->to)) == doctest::Approx(70.0f));
    // One no nearer the party is not shoved.
    const std::vector<mm6r::game::Body> farther{{.at = Vec3(200.0f, 0.0f, 0.0f), .radius = 30.0f}};
    CHECK_FALSE(mm6r::game::shoveOn(Vec3(170.0f, 0.0f, 0.0f), Vec3(150.0f, 0.0f, 0.0f), 40.0f, farther,
                                    Vec2(0.0f), 0.25f));
}
