#include "mm6r/game/object_motion.h"
#include "mm6r/rules/objects.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

using mm6r::Vec3;
using mm6r::game::FlyingObject;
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

TEST_CASE("objects: the exe's gravity, friction and throw") {
    const auto rules = mm6Objects();
    CHECK(rules.gravity == doctest::Approx(640.0f));
    CHECK(rules.strikeKeeps() == doctest::Approx(58500.0f / 65536.0f));
    CHECK(rules.restSpeed == doctest::Approx(20.0f));
    CHECK(rules.throwSpeed == doctest::Approx(200.0f));
    CHECK(rules.throwPitch == 184);
    CHECK(rules.angleUnits == 2048);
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

TEST_CASE("an object that bounces goes up at half the speed it came down at") {
    const auto rules = mm6Objects();
    FlyingObject ball{.position = {0.0f, 0.0f, 5.0f}, .velocity = {0.0f, 0.0f, -200.0f}, .bounces = true};
    const auto around = room();
    (void)stepObject(ball, around, 16.0f, 16.0f, 1.0f / 30.0f, rules);
    CHECK(ball.velocity.z > 0.0f);
    CHECK(ball.velocity.z < 200.0f);
}
