#include "mm6r/game/object_motion.h"
#include "mm6r/rules/objects.h"

#include <doctest/doctest.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

using mm6r::Vec3;
using mm6r::game::FlyingObject;
using mm6r::game::flyMissile;
using mm6r::game::MissileState;
using mm6r::game::ObjectState;
using mm6r::game::ObjectSurroundings;
using mm6r::game::stepObject;

namespace {

mm6r::rules::ObjectRules mm6Objects() {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    auto rules = mm6r::rules::parseObjectRules(text, "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

// Level ground at 0, a wall at x = 500 facing west.
ObjectSurroundings room(bool water = false) {
    return {.ground =
                [water](Vec3) { return std::optional<mm6r::game::Ground>({.height = 0.0f, .water = water}); },
            .pushOut = [](Vec3 at) { return at.x > 500.0f ? Vec3(500.0f, at.y, at.z) : at; },
            .ceiling = {}};
}

} // namespace

TEST_CASE("a missile flies straight on without falling") {
    FlyingObject arrow{
        .position = Vec3(0.0f, 0.0f, 100.0f), .velocity = Vec3(0.0f, 600.0f, 0.0f), .bounces = false};
    const mm6r::game::Target far{.base = Vec3(0.0f, 5000.0f, 0.0f), .radius = 37.0f, .height = 192.0f};
    CHECK(flyMissile(arrow, room(), 16.0f, 16.0f, 0.5f, std::array{far}).state == MissileState::Flying);
    CHECK(arrow.position.y == doctest::Approx(300.0f));
    CHECK(arrow.position.z == doctest::Approx(100.0f));
    CHECK(arrow.velocity.z == doctest::Approx(0.0f));
}

TEST_CASE("a missile strikes a wall, the floor, a ceiling and its target") {
    const mm6r::game::Target far{.base = Vec3(0.0f, 5000.0f, 0.0f), .radius = 37.0f, .height = 192.0f};
    // The wall at x = 500.
    FlyingObject east{
        .position = Vec3(400.0f, 0.0f, 100.0f), .velocity = Vec3(600.0f, 0.0f, 0.0f), .bounces = false};
    CHECK(flyMissile(east, room(), 16.0f, 16.0f, 1.0f, std::array{far}).state == MissileState::Struck);
    CHECK(east.position.x == doctest::Approx(500.0f).epsilon(0.02));
    // The floor.
    FlyingObject down{
        .position = Vec3(0.0f, 0.0f, 50.0f), .velocity = Vec3(0.0f, 0.0f, -600.0f), .bounces = false};
    CHECK(flyMissile(down, room(), 16.0f, 16.0f, 1.0f, std::array{far}).state == MissileState::Struck);
    CHECK(down.position.z <= 0.0f);
    CHECK(down.position.z > -8.0f); // within a step (half its radius)
    // A ceiling at 300.
    auto low = room();
    low.ceiling = [](Vec3) { return std::optional<float>(300.0f); };
    FlyingObject up{
        .position = Vec3(0.0f, 0.0f, 200.0f), .velocity = Vec3(0.0f, 0.0f, 600.0f), .bounces = false};
    CHECK(flyMissile(up, low, 16.0f, 16.0f, 1.0f, std::array{far}).state == MissileState::Struck);
    // The target, met on the way however fast the missile goes.
    const mm6r::game::Target party{.base = Vec3(0.0f, 1000.0f, 0.0f), .radius = 37.0f, .height = 192.0f};
    FlyingObject shot{
        .position = Vec3(0.0f, 0.0f, 100.0f), .velocity = Vec3(0.0f, 6000.0f, 0.0f), .bounces = false};
    CHECK(flyMissile(shot, room(), 16.0f, 16.0f, 1.0f, std::array{party}).state ==
          MissileState::StruckTarget);
    CHECK(shot.position.y == doctest::Approx(1000.0f - 37.0f - 16.0f).epsilon(0.02));
    // Over its head it flies on.
    FlyingObject high{
        .position = Vec3(0.0f, 0.0f, 300.0f), .velocity = Vec3(0.0f, 600.0f, 0.0f), .bounces = false};
    CHECK(flyMissile(high, room(), 16.0f, 16.0f, 2.0f, std::array{party}).state == MissileState::Flying);
    // Of many, the first met; none at all.
    FlyingObject through{
        .position = Vec3(0.0f, 0.0f, 100.0f), .velocity = Vec3(0.0f, 6000.0f, 0.0f), .bounces = false};
    const auto met = flyMissile(through, room(), 16.0f, 16.0f, 1.0f, std::array{far, party});
    CHECK(met.state == MissileState::StruckTarget);
    CHECK(met.target == 1);
    FlyingObject alone{
        .position = Vec3(0.0f, 0.0f, 100.0f), .velocity = Vec3(0.0f, 600.0f, 0.0f), .bounces = false};
    CHECK(flyMissile(alone, room(), 16.0f, 16.0f, 0.5f, {}).state == MissileState::Flying);
    // Into water it sinks.
    FlyingObject wet{
        .position = Vec3(0.0f, 0.0f, 50.0f), .velocity = Vec3(0.0f, 0.0f, -600.0f), .bounces = false};
    CHECK(flyMissile(wet, room(true), 16.0f, 16.0f, 1.0f, {}).state == MissileState::Sunk);
}

TEST_CASE("objects: the exe's gravity, friction and throw") {
    const auto rules = mm6Objects();
    CHECK(rules.gravity == doctest::Approx(640.0f));
    CHECK(rules.strikeKeeps() == doctest::Approx(58500.0f / 65536.0f));
    CHECK(rules.restSpeed == doctest::Approx(20.0f));
    CHECK(rules.throwSpeed == doctest::Approx(200.0f));
    CHECK(rules.throwPitch == 184);
    CHECK(rules.angleUnits == 2048);
    CHECK(rules.splash == 800);
    CHECK(rules.splashAbove == doctest::Approx(60.0f));
    // The friction of a frame, over a second.
    CHECK(rules.groundKeeps(1.0f) ==
          doctest::Approx(std::pow(rules.strikeKeeps(), rules.frictionFramesPerSecond)));
}

TEST_CASE("an object thrown falls, lands, slows on the ground and comes to rest") {
    const auto rules = mm6Objects();
    FlyingObject object{
        .position = {0.0f, 0.0f, 100.0f}, .velocity = {150.0f, 0.0f, 100.0f}, .bounces = false};
    const auto around = room();
    ObjectState state = ObjectState::Moving;
    float highest = 0.0f;
    int frames = 0;
    for (; frames < 2000 && state == ObjectState::Moving; ++frames) {
        state = stepObject(object, around, 16.0f, 16.0f, 1.0f / 60.0f, rules);
        highest = std::max(highest, object.position.z);
    }
    CHECK(state == ObjectState::Resting);
    CHECK(highest > 100.0f);                           // up first
    CHECK(object.position.z == doctest::Approx(1.0f)); // a unit above the ground
    CHECK(object.position.x > 100.0f);                 // it went on
    CHECK(object.position.x < 500.0f);                 // short of the wall
    CHECK(object.velocity == Vec3(0.0f));
}

TEST_CASE("an object turns back off a wall and sinks in water") {
    const auto rules = mm6Objects();
    FlyingObject object{
        .position = {450.0f, 0.0f, 50.0f}, .velocity = {300.0f, 0.0f, 0.0f}, .bounces = false};
    const auto around = room();
    for (int i = 0; i < 30; ++i) {
        (void)stepObject(object, around, 16.0f, 16.0f, 1.0f / 60.0f, rules);
    }
    CHECK(object.position.x <= 500.0f);
    CHECK(object.velocity.x <= 0.0f); // going back west

    FlyingObject wet{.position = {0.0f, 0.0f, 20.0f}, .velocity = {50.0f, 0.0f, 0.0f}, .bounces = false};
    const auto pond = room(true);
    ObjectState state = ObjectState::Moving;
    for (int i = 0; i < 200 && state == ObjectState::Moving; ++i) {
        state = stepObject(wet, pond, 16.0f, 16.0f, 1.0f / 60.0f, rules);
    }
    CHECK(state == ObjectState::Sunk);
}

TEST_CASE("a missile that falls is pulled down as it flies, and strikes the floor") {
    FlyingObject meteor{.position = {0.0f, 0.0f, 500.0f}, .velocity = {300.0f, 0.0f, 0.0f}, .bounces = false};
    CHECK(flyMissile(meteor, room(), 16.0f, 16.0f, 0.25f, {}, 640.0f).state == MissileState::Flying);
    CHECK(meteor.velocity.z == doctest::Approx(-160.0f));
    CHECK(meteor.position.z < 500.0f);
    MissileState state = MissileState::Flying;
    for (int i = 0; i < 100 && state == MissileState::Flying; ++i) {
        state = flyMissile(meteor, room(), 16.0f, 16.0f, 0.05f, {}, 640.0f).state;
    }
    CHECK(state == MissileState::Struck);
}

TEST_CASE("an object that bounces goes up at half the speed it came down at") {
    const auto rules = mm6Objects();
    FlyingObject ball{.position = {0.0f, 0.0f, 5.0f}, .velocity = {0.0f, 0.0f, -200.0f}, .bounces = true};
    const auto around = room();
    (void)stepObject(ball, around, 16.0f, 16.0f, 1.0f / 30.0f, rules);
    CHECK(ball.velocity.z > 0.0f);
    CHECK(ball.velocity.z < 200.0f);
}

TEST_CASE("a missile that bounces turns back off a wall and strikes a target behind it") {
    const auto rules = mm6Objects();
    // Thrown east at the wall; a monster stands back west of where it starts.
    FlyingObject spark{.position = {400.0f, 0.0f, 200.0f}, .velocity = {800.0f, 0.0f, 0.0f}, .bounces = true};
    const std::array targets{
        mm6r::game::Target{.base = {300.0f, 0.0f, 0.0f}, .radius = 30.0f, .height = 300.0f}};
    const auto around = room();
    std::size_t struck = 99;
    ObjectState state = ObjectState::Moving;
    bool turned = false;
    for (int i = 0; i < 300 && state != ObjectState::StruckTarget; ++i) {
        state = stepObject(spark, around, 8.0f, 8.0f, 1.0f / 60.0f, rules, targets, &struck);
        turned = turned || spark.velocity.x < 0.0f;
    }
    CHECK(turned);
    CHECK(state == ObjectState::StruckTarget);
    CHECK(struck == 0);
}

TEST_CASE("an object counts the walls, floors and ceilings it meets in a step") {
    const auto rules = mm6Objects();
    const auto around = room();
    FlyingObject free{.position = {0.0f, 0.0f, 200.0f}, .velocity = {100.0f, 0.0f, 0.0f}, .bounces = true};
    (void)stepObject(free, around, 8.0f, 8.0f, 1.0f / 60.0f, rules);
    CHECK(free.met == 0);
    FlyingObject spark{.position = {400.0f, 0.0f, 200.0f}, .velocity = {800.0f, 0.0f, 0.0f}, .bounces = true};
    int met = 0;
    for (int i = 0; i < 60; ++i) {
        (void)stepObject(spark, around, 8.0f, 8.0f, 1.0f / 60.0f, rules);
        met += spark.met;
    }
    CHECK(met > 0);
}
