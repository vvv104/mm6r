#include "mm6r/game/collision.h"
#include "mm6r/game/party_motion.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <ostream>

#include "support/terrain_tiles.h"

using mm6r::Vec3;
using mm6r::game::Ground;
using mm6r::game::MotionInput;
using mm6r::game::PartyBody;
using mm6r::game::stepParty;
using mm6r::game::Surroundings;
using mm6r::game::terrainHeight;
using mm6r::game::terrainSteep;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

mm6r::rules::Movement movement() {
    return {.speed = 800.0f,
            .runFactor = 2.0f,
            .backFactor = 1.0f,
            .strafeFactor = 1.0f,
            .turnRate = kPi,
            .eyeHeight = 160.0f,
            .gravity = 2000.0f,
            .jumpSpeed = 600.0f,
            .radius = 40.0f,
            .height = 192.0f,
            .stepHeight = 32.0f,
            .steepRise = 512.0f,
            .reach = 384.0f,
            .fallHeight = 512.0f,
            .fallDamagePercent = 10.0f,
            .steepestClimb = 0.7853982f,
            .flyCeiling = 3000.0f,
            .flyRunFactor = 4.0f,
            .runsAllWays = false,
            .followsSlopesDown = true};
}

Surroundings ground(const std::function<float(Vec3)>& height, const std::function<bool(Vec3)>& steep = {},
                    Vec3 steepNormal = Vec3(0.0f, 0.0f, 1.0f)) {
    return {.ground = [height, steep, steepNormal](Vec3 p) -> std::optional<Ground> {
                return Ground{
                    .height = height(p), .steep = steep && steep(p), .water = false, .normal = steepNormal};
            },
            .pushOut = {},
            .ceiling = {},
            .blocked = {}};
}

Surroundings flat(float height) {
    return ground([height](Vec3) { return height; });
}

} // namespace

TEST_CASE("stepParty turns and walks along the yaw") {
    PartyBody body;
    stepParty(body, {.turn = 1.0f}, movement(), 0.5f, flat(0.0f));
    CHECK(body.placement.yaw == doctest::Approx(kPi / 2.0f)); // half a second at pi per second: north

    stepParty(body, {.forward = 1.0f}, movement(), 0.25f, flat(0.0f));
    CHECK(body.placement.position.x == doctest::Approx(0.0f).epsilon(0.001));
    CHECK(body.placement.position.y == doctest::Approx(200.0f));

    // Facing north, strafing right goes east; backward goes south.
    stepParty(body, {.strafe = 1.0f}, movement(), 0.25f, flat(0.0f));
    CHECK(body.placement.position.x == doctest::Approx(200.0f));
    stepParty(body, {.forward = -1.0f}, movement(), 0.25f, flat(0.0f));
    CHECK(body.placement.position.y == doctest::Approx(0.0f).epsilon(0.001));
}

namespace {

// A floor west of x 100 only; none beyond (a gap between floors).
Surroundings ledge() {
    auto around = flat(0.0f);
    around.ground = [](Vec3 p) -> std::optional<Ground> {
        if (p.x >= 100.0f) {
            return std::nullopt;
        }
        return Ground{.height = 0.0f, .steep = false, .water = false, .normal = Vec3(0.0f, 0.0f, 1.0f)};
    };
    around.floored = [](Vec3 p) { return p.x < 100.0f; };
    return around;
}

} // namespace

TEST_CASE("stepParty takes no step over no floor, walking or jumping, read from the exe") {
    // 0x4647ee: a step whose end has no floor is not taken.
    PartyBody body{.placement = {.position = {90.0f, 0.0f, 0.0f}}};
    stepParty(body, {.forward = 1.0f}, movement(), 0.25f, ledge());
    CHECK(body.placement.position.x == doctest::Approx(90.0f));
    CHECK(body.onGround);
    for (int i = 0; i < 300; ++i) {
        stepParty(body, {.forward = 1.0f, .jump = (i % 60) < 30}, movement(), 1.0f / 60.0f, ledge());
    }
    CHECK(body.placement.position.x < 100.0f);
    CHECK(body.placement.position.z > -1.0f);
}

TEST_CASE("stepParty puts a party over no floor back where it last had one, read from the exe") {
    // 0x463b3a: no floor under the party, it goes back to the place kept at
    // 0x463b6e, the last with a floor.
    PartyBody body{.placement = {.position = {50.0f, 0.0f, 0.0f}}};
    stepParty(body, {}, movement(), 1.0f / 60.0f, ledge());
    body.placement.position = {300.0f, 0.0f, 0.0f};
    stepParty(body, {}, movement(), 1.0f / 60.0f, ledge());
    CHECK(body.placement.position.x == doctest::Approx(50.0f));
    CHECK(body.placement.position.z == doctest::Approx(0.0f));
    // Where nothing says what has a floor (outdoors), nothing is put back.
    PartyBody free{.placement = {.position = {300.0f, 0.0f, 0.0f}}};
    stepParty(free, {}, movement(), 1.0f / 60.0f, flat(0.0f));
    CHECK(free.placement.position.x == doctest::Approx(300.0f));
}

TEST_CASE("stepParty adds forward and to the side, as the exe: faster diagonally") {
    PartyBody body;
    stepParty(body, {.forward = 1.0f, .strafe = 1.0f}, movement(), 1.0f, flat(0.0f));
    const float distance = std::hypot(body.placement.position.x, body.placement.position.y);
    CHECK(distance == doctest::Approx(800.0f * std::numbers::sqrt2_v<float>));
}

TEST_CASE("stepParty runs forward and turns faster, walks back and to the side, read from the exe") {
    auto rules = movement();
    rules.strafeFactor = 0.5f;
    PartyBody run;
    stepParty(run, {.forward = 1.0f, .run = true}, rules, 1.0f, flat(0.0f));
    CHECK(run.placement.position.x == doctest::Approx(1600.0f));
    PartyBody back;
    stepParty(back, {.forward = -1.0f, .run = true}, rules, 1.0f, flat(0.0f));
    CHECK(back.placement.position.x == doctest::Approx(-800.0f));
    PartyBody side;
    stepParty(side, {.strafe = 1.0f, .run = true}, rules, 1.0f, flat(0.0f));
    CHECK(side.placement.position.y == doctest::Approx(-400.0f));
    PartyBody turn;
    stepParty(turn, {.turn = 1.0f, .run = true}, rules, 0.25f, flat(0.0f));
    CHECK(turn.placement.yaw == doctest::Approx(kPi / 2.0f));
}

TEST_CASE("stepParty keeps the party on sloping ground") {
    PartyBody body;
    const auto slope = ground([](Vec3 p) { return p.x * 0.5f; }); // gentle, up east
    for (int i = 0; i < 10; ++i) {
        CHECK(stepParty(body, {.forward = 1.0f}, movement(), 0.05f, slope) == doctest::Approx(0.0f));
    }
    CHECK(body.onGround);
    CHECK(body.placement.position.z == doctest::Approx(body.placement.position.x * 0.5f));
    // Downhill along a gentle slope it stays on the ground too.
    body.placement.yaw = kPi;
    stepParty(body, {.forward = 1.0f}, movement(), 0.05f, slope);
    CHECK(body.onGround);
}

TEST_CASE("stepParty hops down a slope as the exe does unless it follows slopes down") {
    const auto slope = ground([](Vec3 p) { return -p.x * 0.5f; }); // gentle, down east
    auto rules = movement();
    rules.followsSlopesDown = false;
    PartyBody hops;
    stepParty(hops, {.forward = 1.0f}, rules, 0.05f, slope);
    CHECK_FALSE(hops.onGround);
    rules.followsSlopesDown = true;
    PartyBody keeps;
    stepParty(keeps, {.forward = 1.0f}, rules, 0.05f, slope);
    CHECK(keeps.onGround);
}

TEST_CASE("stepParty runs back and to the side too only with the knob") {
    auto rules = movement();
    rules.backFactor = 0.5f;
    rules.strafeFactor = 0.5f;
    PartyBody back;
    stepParty(back, {.forward = -1.0f, .run = true}, rules, 1.0f, flat(0.0f));
    CHECK(back.placement.position.x == doctest::Approx(-400.0f));
    rules.runsAllWays = true;
    PartyBody fast;
    stepParty(fast, {.forward = -1.0f, .strafe = 1.0f, .run = true}, rules, 1.0f, flat(0.0f));
    CHECK(fast.placement.position.x == doctest::Approx(-800.0f));
    CHECK(fast.placement.position.y == doctest::Approx(-800.0f));
}

TEST_CASE("stepParty falls off a ledge and lands") {
    PartyBody body;
    body.placement.position = {0.0f, 0.0f, 500.0f};
    const auto ledge = ground([](Vec3 p) { return p.x < 10.0f ? 500.0f : 0.0f; });
    stepParty(body, {.forward = 1.0f}, movement(), 0.05f, ledge); // walks past the edge
    CHECK_FALSE(body.onGround);
    float landed = 0.0f;
    for (int i = 0; i < 100 && landed == 0.0f; ++i) {
        landed = stepParty(body, {}, movement(), 0.01f, ledge);
    }
    CHECK(body.onGround);
    CHECK(body.placement.position.z == doctest::Approx(0.0f));
    // It fell the 500 from the ledge.
    CHECK(landed == doctest::Approx(500.0f));
}

TEST_CASE("stepParty jumps from the ground and comes back down") {
    PartyBody body;
    stepParty(body, {.jump = true}, movement(), 0.01f, flat(0.0f));
    CHECK_FALSE(body.onGround);
    float top = 0.0f;
    for (int i = 0; i < 200 && !body.onGround; ++i) {
        stepParty(body, {.jump = true}, movement(), 0.01f, flat(0.0f)); // no second jump in the air
        top = std::max(top, body.placement.position.z);
    }
    CHECK(body.onGround);
    CHECK(top == doctest::Approx(90.0f).epsilon(0.05)); // 600^2 / (2 * 2000)
    // Held on after the landing it jumps no more: a jump a press (the exe's X).
    stepParty(body, {.jump = true}, movement(), 0.01f, flat(0.0f));
    CHECK(body.onGround);
    stepParty(body, {}, movement(), 0.01f, flat(0.0f));
    stepParty(body, {.jump = true}, movement(), 0.01f, flat(0.0f));
    CHECK_FALSE(body.onGround);
}

TEST_CASE("stepParty keeps its height where no ground is known") {
    PartyBody body;
    body.placement.position = {0.0f, 0.0f, 300.0f};
    const Surroundings none{
        .ground = [](Vec3) { return std::optional<Ground>(); }, .pushOut = {}, .ceiling = {}, .blocked = {}};
    stepParty(body, {.forward = 1.0f}, movement(), 0.1f, none);
    CHECK(body.onGround);
    CHECK(body.placement.position.z == doctest::Approx(300.0f));
    CHECK(body.placement.position.x == doctest::Approx(80.0f));
}

TEST_CASE("stepParty walks up a step but not up a higher rise") {
    PartyBody body;
    const auto step = ground([](Vec3 p) { return p.x > 50.0f ? 30.0f : 0.0f; });
    for (int i = 0; i < 10; ++i) {
        stepParty(body, {.forward = 1.0f}, movement(), 0.02f, step);
    }
    CHECK(body.placement.position.x > 100.0f);
    CHECK(body.placement.position.z == doctest::Approx(30.0f));

    PartyBody blocked;
    const auto wall = ground([](Vec3 p) { return p.x > 50.0f ? 100.0f : 0.0f; });
    for (int i = 0; i < 10; ++i) {
        stepParty(blocked, {.forward = 1.0f}, movement(), 0.02f, wall);
    }
    CHECK(blocked.placement.position.x <= 50.0f);
    CHECK(blocked.placement.position.z == doctest::Approx(0.0f));
    // A jump gets it up there.
    stepParty(blocked, {.jump = true}, movement(), 0.02f, wall);
    for (int i = 0; i < 100 && (!blocked.onGround || blocked.placement.position.x <= 50.0f); ++i) {
        stepParty(blocked, {.forward = 1.0f}, movement(), 0.01f, wall);
    }
    CHECK(blocked.placement.position.x > 50.0f);
    CHECK(blocked.placement.position.z == doctest::Approx(100.0f));
}

TEST_CASE(
    "stepParty slides on a steep slope: into it turns along it, gravity pulls down, read from the exe") {
    // A slope rising to the east, its normal leaning west.
    const Vec3 normal = glm::normalize(Vec3(-2.0f, 0.0f, 1.0f));
    const auto cliff = ground([](Vec3 p) { return std::max(0.0f, (p.x - 50.0f) * 2.0f); },
                              [](Vec3 p) { return p.x > 50.0f; }, normal);
    // Walking north along it: the party goes north and slides west, down.
    PartyBody along;
    along.placement.position = {200.0f, 0.0f, 300.0f};
    along.placement.yaw = kPi / 2.0f;
    for (int i = 0; i < 10; ++i) {
        stepParty(along, {.forward = 1.0f}, movement(), 0.02f, cliff);
    }
    CHECK(along.placement.position.y > 100.0f);
    CHECK(along.placement.position.x < 200.0f);
    // Running up it is walking up it, and slow: what the slope takes of each
    // step's rise is not kept for the next (the exe's).
    PartyBody walk;
    PartyBody run;
    walk.placement.position = run.placement.position = {200.0f, 0.0f, 300.0f};
    const auto slope = ground([](Vec3 p) { return p.x * 0.5f; }, [](Vec3) { return true; },
                              glm::normalize(Vec3(-0.5f, 0.0f, 1.0f)));
    walk.placement.position.z = run.placement.position.z = 100.0f;
    for (int i = 0; i < 50; ++i) {
        stepParty(walk, {.forward = 1.0f}, movement(), 0.02f, slope);
        stepParty(run, {.forward = 1.0f, .run = true}, movement(), 0.02f, slope);
    }
    CHECK(run.placement.position.x == doctest::Approx(walk.placement.position.x));
    CHECK(walk.placement.position.x > 200.0f);
    CHECK(walk.placement.position.x < 200.0f + (800.0f * 0.5f));
    // Walking straight up a steeper one the party barely creeps, then slides back.
    PartyBody up;
    up.placement.position = {200.0f, 0.0f, 300.0f};
    for (int i = 0; i < 10; ++i) {
        stepParty(up, {.forward = 1.0f}, movement(), 0.02f, cliff);
    }
    CHECK(up.placement.position.x < 200.0f + (800.0f * 0.2f * 0.5f));
}

TEST_CASE(
    "stepParty does not step from level ground up onto a steep slope, each axis apart, read from the exe") {
    // Level west of x 100, a steep slope rising east beyond.
    const auto foot = ground([](Vec3 p) { return std::max(0.0f, (p.x - 100.0f) * 2.0f); },
                             [](Vec3 p) { return p.x > 100.0f; }, glm::normalize(Vec3(-2.0f, 0.0f, 1.0f)));
    // Straight at it the party stops at its foot.
    PartyBody into;
    for (int i = 0; i < 50; ++i) {
        stepParty(into, {.forward = 1.0f}, movement(), 0.02f, foot);
    }
    CHECK(into.placement.position.x <= 100.0f);
    CHECK(into.placement.position.z == doctest::Approx(0.0f));
    // At it at an angle, it goes on along the foot.
    PartyBody aslant;
    aslant.placement.yaw = kPi / 4.0f;
    for (int i = 0; i < 50; ++i) {
        stepParty(aslant, {.forward = 1.0f}, movement(), 0.02f, foot);
    }
    CHECK(aslant.placement.position.x <= 100.0f);
    CHECK(aslant.placement.position.y == doctest::Approx(800.0f * std::numbers::sqrt2_v<float> / 2.0f));
}

TEST_CASE("stepParty on a steep slope: it slides standing, cannot jump, climbs only a slope not too steep") {
    // A slope rising east at `rise` per unit, all of it steep.
    const auto slope = [](float rise) {
        return ground([rise](Vec3 p) { return p.x * rise; }, [](Vec3) { return true; },
                      glm::normalize(Vec3(-rise, 0.0f, 1.0f)));
    };
    const auto start = [](float rise) {
        PartyBody body;
        body.placement.position = {1000.0f, 0.0f, 1000.0f * rise};
        return body;
    };
    // The steepest climb is 45 degrees: a slope rising less than 1 per unit
    // is climbed, a steeper one not.
    auto standing = start(2.0f);
    for (int i = 0; i < 50; ++i) {
        stepParty(standing, {.jump = true}, movement(), 0.02f, slope(2.0f));
        CHECK(standing.onGround);
    }
    CHECK(standing.placement.position.x < 1000.0f);
    auto steep = start(2.0f);
    auto gentle = start(0.75f);
    for (int i = 0; i < 50; ++i) {
        stepParty(steep, {.forward = 1.0f}, movement(), 0.02f, slope(2.0f));
        stepParty(gentle, {.forward = 1.0f}, movement(), 0.02f, slope(0.75f));
    }
    CHECK(steep.placement.position.x < 1000.0f);
    CHECK(gentle.placement.position.x > 1000.0f);
    // The same however long the frames.
    auto fine = start(0.75f);
    for (int i = 0; i < 1000; ++i) {
        stepParty(fine, {.forward = 1.0f}, movement(), 0.001f, slope(0.75f));
    }
    CHECK(fine.placement.position.x == doctest::Approx(gentle.placement.position.x).epsilon(0.02));
}

TEST_CASE("stepParty down a steep slope as the exe: each step down leaves it in the air, falls that hurt") {
    // Steep, falling east at 1.2 per unit; the exe's speed and gravity.
    constexpr float kRise = 1.2f;
    const auto slope = ground([](Vec3 p) { return -p.x * kRise; }, [](Vec3) { return true; },
                              glm::normalize(Vec3(kRise, 0.0f, 1.0f)));
    auto rules = movement();
    rules.speed = 384.0f;
    rules.gravity = 640.0f;
    rules.steepestClimb = 0.8726646f; // 50 degrees
    rules.followsSlopesDown = false;
    PartyBody body;
    body.placement.position = {0.0f, 0.0f, 0.0f};
    float most = 0.0f;
    for (int i = 0; i < 400; ++i) {
        most = std::max(most, stepParty(body, {.forward = 1.0f}, rules, 1.0f / 60.0f, slope));
    }
    // Sinking below where it stood, it stays a unit above that, its vertical
    // speed spent: the ground drops away under it and it falls from rest,
    // so far that it hurts (read from the exe).
    CHECK(most > rules.fallHeight);
    CHECK(body.placement.position.x > 1000.0f);
}

TEST_CASE("stepParty with Water Walk walks onto water") {
    const Surroundings shore{.ground = [](Vec3 p) -> std::optional<Ground> {
                                 return Ground{.height = 0.0f,
                                               .steep = false,
                                               .water = p.x > 50.0f,
                                               .normal = Vec3(0.0f, 0.0f, 1.0f)};
                             },
                             .pushOut = {},
                             .ceiling = {},
                             .blocked = {}};
    PartyBody body;
    for (int i = 0; i < 20; ++i) {
        stepParty(body, {.forward = 1.0f, .waterWalk = true}, movement(), 0.02f, shore);
    }
    CHECK(body.placement.position.x > 50.0f);
    CHECK(body.onGround);
}

TEST_CASE("stepParty is stopped at the edge of water unless it jumps") {
    // Water east of x = 50, at the same height as the shore.
    const Surroundings shore{.ground = [](Vec3 p) -> std::optional<Ground> {
                                 return Ground{.height = 0.0f,
                                               .steep = false,
                                               .water = p.x > 50.0f,
                                               .normal = Vec3(0.0f, 0.0f, 1.0f)};
                             },
                             .pushOut = {},
                             .ceiling = {},
                             .blocked = {}};
    PartyBody body;
    for (int i = 0; i < 20; ++i) {
        stepParty(body, {.forward = 1.0f}, movement(), 0.02f, shore);
    }
    CHECK(body.placement.position.x <= 50.0f);

    // A jump forward lands on the water, and on it the party walks on.
    stepParty(body, {.jump = true}, movement(), 0.02f, shore);
    for (int i = 0; i < 100 && !body.onGround; ++i) {
        stepParty(body, {.forward = 1.0f}, movement(), 0.01f, shore);
    }
    CHECK(body.placement.position.x > 50.0f);
    const float landed = body.placement.position.x;
    stepParty(body, {.forward = 1.0f}, movement(), 0.1f, shore);
    CHECK(body.placement.position.x > landed);
    // And it walks back out of the water.
    body.placement.yaw = kPi;
    for (int i = 0; i < 40; ++i) {
        stepParty(body, {.forward = 1.0f}, movement(), 0.02f, shore);
    }
    CHECK(body.placement.position.x < 50.0f);
}

TEST_CASE("stepParty bumps its head on a ceiling") {
    Surroundings room = flat(0.0f);
    room.ceiling = [](Vec3) { return std::optional<float>(240.0f); }; // 48 above the party's head
    PartyBody body;
    stepParty(body, {.jump = true}, movement(), 0.01f, room);
    float top = 0.0f;
    for (int i = 0; i < 200 && !body.onGround; ++i) {
        stepParty(body, {}, movement(), 0.01f, room);
        top = std::max(top, body.placement.position.z);
    }
    CHECK(body.onGround);
    CHECK(top == doctest::Approx(48.0f)); // stopped by the ceiling instead of rising to 90
}

TEST_CASE("stepParty cannot walk into a passage lower than the party") {
    Surroundings tunnel = flat(0.0f);
    tunnel.ceiling = [](Vec3 p) { return std::optional<float>(p.x > 50.0f ? 150.0f : 1000.0f); };
    PartyBody body;
    for (int i = 0; i < 20; ++i) {
        stepParty(body, {.forward = 1.0f}, movement(), 0.02f, tunnel);
    }
    CHECK(body.placement.position.x <= 50.0f);

    Surroundings hall = flat(0.0f);
    hall.ceiling = [](Vec3 p) { return std::optional<float>(p.x > 50.0f ? 250.0f : 1000.0f); };
    PartyBody walker;
    for (int i = 0; i < 20; ++i) {
        stepParty(walker, {.forward = 1.0f}, movement(), 0.02f, hall);
    }
    CHECK(walker.placement.position.x > 50.0f);
}

TEST_CASE("stepParty walks under a ceiling lower than its top by less than the give (the exe's upper ball)") {
    // The doorway of the Abandoned Temple: 189 from the sill to the lintel, the party 192 tall.
    auto rules = movement();
    rules.ceilingGive = 31.0f;
    Surroundings door = flat(0.0f);
    door.ceiling = [](Vec3 p) { return std::optional<float>(p.x > 50.0f ? 189.0f : 1000.0f); };
    PartyBody body;
    for (int i = 0; i < 20; ++i) {
        stepParty(body, {.forward = 1.0f}, rules, 0.02f, door);
    }
    CHECK(body.placement.position.x > 50.0f);
    // Lower than its top less the give, it does not.
    Surroundings tunnel = flat(0.0f);
    tunnel.ceiling = [](Vec3 p) { return std::optional<float>(p.x > 50.0f ? 160.0f : 1000.0f); };
    PartyBody stopped;
    for (int i = 0; i < 20; ++i) {
        stepParty(stopped, {.forward = 1.0f}, rules, 0.02f, tunnel);
    }
    CHECK(stopped.placement.position.x <= 50.0f);
}

TEST_CASE("indoorSurroundings: a wall over a doorway lower than the party by less than the give does not "
          "hold it off") {
    // The front of a lintel 189 over the floor, the party 192 tall: the exe's
    // upper ball meets it only once its middle (192 - 31) is as high.
    mm6r::game::Collider collider;
    const std::array<Vec3, 4> lintel{
        Vec3{-500.0f, 0.0f, 189.0f}, {500.0f, 0.0f, 189.0f}, {500.0f, 0.0f, 400.0f}, {-500.0f, 0.0f, 400.0f}};
    collider.addFace(lintel, {0.0f, -1.0f, 0.0f});
    auto rules = movement();
    rules.ceilingGive = 31.0f;
    const auto around = mm6r::game::indoorSurroundings(collider, rules);
    CHECK(around.pushOut(Vec3(0.0f, -20.0f, 0.0f)).y == doctest::Approx(-20.0f));
    // Lower than that, it does.
    CHECK(around.pushOut(Vec3(0.0f, -20.0f, 40.0f)).y == doctest::Approx(-40.0f));
}

TEST_CASE("indoorSurroundings: the ground is the floor raised by the lift, as the exe stands the party") {
    // Found in the exe at 0x463c8d-0x463ce4: indoors the party at or below a
    // floor + 1 is put at the floor + 1.
    mm6r::game::Collider collider;
    const std::array<Vec3, 4> floor{Vec3{-500.0f, -500.0f, 128.0f},
                                    {500.0f, -500.0f, 128.0f},
                                    {500.0f, 500.0f, 128.0f},
                                    {-500.0f, 500.0f, 128.0f}};
    collider.addFace(floor, {0.0f, 0.0f, 1.0f});
    auto rules = movement();
    rules.indoorLift = 1.0f;
    const auto around = mm6r::game::indoorSurroundings(collider, rules);
    const auto ground = around.ground(Vec3(0.0f, 0.0f, 128.0f));
    REQUIRE(ground.has_value());
    CHECK(ground->height == doctest::Approx(129.0f));
}

TEST_CASE("stepParty is pushed out of walls") {
    PartyBody body;
    Surroundings walled = flat(0.0f);
    walled.pushOut = [](Vec3 feet) { return Vec3(std::min(feet.x, 60.0f), feet.y, feet.z); };
    stepParty(body, {.forward = 1.0f, .strafe = -1.0f}, movement(), 0.5f, walled); // north-east, into x = 60
    CHECK(body.placement.position.x == doctest::Approx(60.0f));
    CHECK(body.placement.position.y > 200.0f); // slid along the wall
}

TEST_CASE("stepParty stops at a monster instead of sliding round it, as the exe") {
    // A monster's cylinder of 30 at the origin; the party touches it from the east.
    Surroundings field = flat(0.0f);
    field.blocked = [](Vec3 from, Vec3 to) {
        const float there = std::hypot(to.x, to.y);
        return there < 70.0f && there < std::hypot(from.x, from.y);
    };
    PartyBody body;
    body.placement.position = {70.0f, 0.0f, 0.0f};
    body.placement.yaw = kPi * 0.75f; // north-west: past it, but a little into it
    stepParty(body, {.forward = 1.0f}, movement(), 0.05f, field);
    CHECK(body.placement.position.x == doctest::Approx(70.0f));
    CHECK(body.placement.position.y == doctest::Approx(0.0f));
    body.placement.yaw = 0.0f; // east: away
    stepParty(body, {.forward = 1.0f}, movement(), 0.05f, field);
    CHECK(body.placement.position.x == doctest::Approx(110.0f));
}

TEST_CASE("terrainHeight follows the drawn triangles") {
    auto map = mm6r::test::terrainOf(0);
    // Corner (row 64, column 64) is the map's centre (0, 0); raise it to 10 (x 32 = 320 units).
    map.heights[(64 * mm6r::data::kOdmCells) + 64] = 10;
    CHECK(terrainHeight(map, Vec3(0.0f)) == doctest::Approx(320.0f));
    // Cell (row 64, column 64) lies east and south of the centre; its diagonal runs from the
    // north-west corner (the centre) to the south-east one.
    CHECK(terrainHeight(map, {256.0f, -256.0f, 0.0f}) == doctest::Approx(160.0f)); // on the diagonal
    CHECK(terrainHeight(map, {384.0f, -128.0f, 0.0f}) == doctest::Approx(80.0f));  // north-east triangle
    CHECK(terrainHeight(map, {128.0f, -384.0f, 0.0f}) == doctest::Approx(80.0f));  // south-west triangle
    CHECK(terrainHeight(map, {-256.0f, 256.0f, 0.0f}) == doctest::Approx(160.0f)); // the cell north-west
    CHECK(terrainHeight(map, {5000.0f, 5000.0f, 0.0f}) == doctest::Approx(0.0f));
    CHECK(terrainHeight(map, {90000.0f, 0.0f, 0.0f}) == doctest::Approx(0.0f)); // outside: the edge
    CHECK(terrainHeight(mm6r::data::OdmMap{}, Vec3(0.0f)) == doctest::Approx(0.0f));
}

TEST_CASE("rayTerrain: where a ray meets the terrain, a hill hiding what is behind it") {
    auto map = mm6r::test::terrainOf(0);
    map.heights[(64 * mm6r::data::kOdmCells) + 64] = 10; // a hill of 320 at the centre
    const Vec3 east(1.0f, 0.0f, 0.0f);
    const auto hit = mm6r::game::rayTerrain(map, {-2000.0f, 0.0f, 160.0f}, east, 5000.0f);
    REQUIRE(hit.has_value());
    // The hill rises from x = -512 to 320 at the centre: 160 high at x = -256.
    CHECK(*hit == doctest::Approx(1744.0f).epsilon(0.01));
    CHECK_FALSE(mm6r::game::rayTerrain(map, {-2000.0f, 0.0f, 160.0f}, east, 1000.0f).has_value()); // short
    CHECK_FALSE(mm6r::game::rayTerrain(map, {-2000.0f, 0.0f, 400.0f}, east, 5000.0f).has_value()); // over it
    CHECK_FALSE(mm6r::game::rayTerrain(mm6r::data::OdmMap{}, Vec3(0.0f, 0.0f, 160.0f), east, 5000.0f));
}

TEST_CASE("terrainSteep: the corners of the triangle under a point differ by more than the rise, read from "
          "the exe") {
    auto map = mm6r::test::terrainOf(0);
    // Raising the centre corner by 320: the triangles at it rise 320.
    map.heights[(64 * mm6r::data::kOdmCells) + 64] = 10;
    CHECK(terrainSteep(map, {384.0f, -128.0f, 0.0f}, 300.0f));
    CHECK_FALSE(terrainSteep(map, {384.0f, -128.0f, 0.0f}, 512.0f));
    CHECK_FALSE(terrainSteep(map, {5000.0f, 5000.0f, 0.0f}, 1.0f)); // flat
    CHECK_FALSE(terrainSteep(mm6r::data::OdmMap{}, Vec3(0.0f), 1.0f));
}

TEST_CASE("terrainSteep judges the very triangle a point is in, up to its edge") {
    auto map = mm6r::test::terrainOf(0);
    // Raising the south-west corner of cell (64, 64) by 640 makes its south-west triangle steep and
    // leaves the north-east one flat.
    map.heights[(65 * mm6r::data::kOdmCells) + 64] = 20;
    CHECK(terrainSteep(map, {256.0f, -256.5f, 0.0f}, 512.0f));
    CHECK_FALSE(terrainSteep(map, {256.5f, -256.0f, 0.0f}, 512.0f));
}

TEST_CASE("onTerrain: on the ground, not on a model above it") {
    auto map = mm6r::test::terrainOf(0);
    CHECK(mm6r::game::onTerrain(map, {0.0f, 0.0f, 0.0f}));
    CHECK(mm6r::game::onTerrain(map, {0.0f, 0.0f, 16.0f}));
    CHECK_FALSE(mm6r::game::onTerrain(map, {0.0f, 0.0f, 100.0f})); // on a bridge
}

TEST_CASE("stepParty flies: a jump, the jump again in the air, and it keeps its height") {
    PartyBody body;
    // On the ground the jump is a jump, Fly or not.
    stepParty(body, {.jump = true, .fly = true, .jumpFlies = true}, movement(), 0.01f, flat(0.0f));
    CHECK_FALSE(body.onGround);
    CHECK_FALSE(body.flying);
    // Held on, it does not lift the party: only pressed again.
    stepParty(body, {.jump = true, .fly = true, .jumpFlies = true}, movement(), 0.01f, flat(0.0f));
    CHECK_FALSE(body.flying);
    stepParty(body, {.fly = true, .jumpFlies = true}, movement(), 0.01f, flat(0.0f));
    // Not asked for (the original's: the jump does nothing in the air), pressed again it does not.
    PartyBody exe = body;
    stepParty(exe, {.jump = true, .fly = true}, movement(), 0.01f, flat(0.0f));
    CHECK_FALSE(exe.flying);
    const float before = body.placement.position.z;
    stepParty(body, {.jump = true, .fly = true, .jumpFlies = true}, movement(), 0.1f, flat(0.0f));
    CHECK(body.flying);
    CHECK(body.placement.position.z == doctest::Approx(before + 80.0f));
    // Held on, it goes on up.
    stepParty(body, {.jump = true, .fly = true, .jumpFlies = true}, movement(), 0.1f, flat(0.0f));
    CHECK(body.placement.position.z == doctest::Approx(before + 160.0f));
    // Let go of, it hangs where it is.
    const float high = body.placement.position.z;
    for (int i = 0; i < 50; ++i) {
        stepParty(body, {.fly = true}, movement(), 0.02f, flat(0.0f));
    }
    CHECK(body.placement.position.z == doctest::Approx(high));
    // Without Fly the jump in the air does nothing.
    PartyBody plain;
    stepParty(plain, {.jump = true, .jumpFlies = true}, movement(), 0.01f, flat(0.0f));
    stepParty(plain, {.jumpFlies = true}, movement(), 0.01f, flat(0.0f));
    stepParty(plain, {.jump = true, .jumpFlies = true}, movement(), 0.01f, flat(0.0f));
    CHECK_FALSE(plain.flying);
}

TEST_CASE("stepParty flies up from the ground, no higher than the ceiling of flight, and down to land") {
    PartyBody body;
    stepParty(body, {.fly = true, .rise = 1.0f}, movement(), 1.0f, flat(0.0f));
    CHECK(body.flying);
    CHECK_FALSE(body.onGround);
    CHECK(body.placement.position.z == doctest::Approx(800.0f));
    for (int i = 0; i < 10; ++i) {
        stepParty(body, {.fly = true, .rise = 1.0f}, movement(), 1.0f, flat(0.0f));
    }
    CHECK(body.placement.position.z == doctest::Approx(3000.0f));
    // Down onto the ground: it lands, hurting no one.
    float fell = 0.0f;
    for (int i = 0; i < 10 && !body.onGround; ++i) {
        fell = stepParty(body, {.fly = true, .rise = -1.0f}, movement(), 0.5f, flat(100.0f));
    }
    CHECK(body.onGround);
    CHECK_FALSE(body.flying);
    CHECK(body.placement.position.z == doctest::Approx(100.0f));
    CHECK(fell == 0.0f);
    // Down on the ground it stays.
    stepParty(body, {.fly = true, .rise = -1.0f}, movement(), 0.5f, flat(100.0f));
    CHECK(body.placement.position.z == doctest::Approx(100.0f));
    CHECK(body.onGround);
}

TEST_CASE("stepParty: the land key and Fly gone end the flight, and it falls") {
    PartyBody body;
    stepParty(body, {.fly = true, .rise = 1.0f}, movement(), 1.0f, flat(0.0f));
    // Let down by the land key it falls and lands unhurt.
    stepParty(body, {.fly = true, .land = true}, movement(), 0.01f, flat(0.0f));
    CHECK_FALSE(body.flying);
    float fell = 0.0f;
    for (int i = 0; i < 500 && !body.onGround; ++i) {
        fell = stepParty(body, {.fly = true}, movement(), 0.01f, flat(0.0f));
    }
    CHECK(body.onGround);
    CHECK(fell == 0.0f);
    // Fly gone (its time, its caster's spell points) it falls, and the fall counts.
    stepParty(body, {.fly = true, .rise = 1.0f}, movement(), 1.0f, flat(0.0f));
    stepParty(body, {}, movement(), 0.01f, flat(0.0f));
    CHECK_FALSE(body.flying);
    for (int i = 0; i < 500 && !body.onGround; ++i) {
        fell = stepParty(body, {}, movement(), 0.01f, flat(0.0f));
    }
    CHECK(body.onGround);
    CHECK(fell == doctest::Approx(800.0f).epsilon(0.02));
}

TEST_CASE("stepParty in free look flies forward the way the view looks") {
    PartyBody body;
    stepParty(body, {.fly = true, .rise = 1.0f}, movement(), 1.0f, flat(0.0f));
    const Vec3 from = body.placement.position;
    // Looking 30 degrees up, ahead: along the view at the walking speed.
    stepParty(body, {.forward = 1.0f, .fly = true, .pitch = kPi / 6.0f}, movement(), 0.5f, flat(0.0f));
    CHECK(body.placement.position.x - from.x == doctest::Approx(400.0f * std::cos(kPi / 6.0f)));
    CHECK(body.placement.position.z - from.z == doctest::Approx(400.0f * std::sin(kPi / 6.0f)));
    // Back, the other way; down into the ground it lands.
    const Vec3 at = body.placement.position;
    stepParty(body, {.forward = -1.0f, .fly = true, .pitch = kPi / 6.0f}, movement(), 0.5f, flat(0.0f));
    CHECK(body.placement.position.z - at.z == doctest::Approx(-400.0f * std::sin(kPi / 6.0f)));
    for (int i = 0; i < 50 && !body.onGround; ++i) {
        stepParty(body, {.forward = 1.0f, .fly = true, .pitch = -kPi / 3.0f}, movement(), 0.1f, flat(0.0f));
    }
    CHECK(body.onGround);
    CHECK_FALSE(body.flying);
    // On the ground the view does not lift it.
    stepParty(body, {.forward = 1.0f, .fly = true, .pitch = kPi / 3.0f}, movement(), 0.1f, flat(0.0f));
    CHECK(body.onGround);
    CHECK(body.placement.position.z == doctest::Approx(0.0f));
}

TEST_CASE("stepParty in flight runs four times the walk, as fast every way") {
    PartyBody body;
    stepParty(body, {.fly = true, .rise = 1.0f}, movement(), 1.0f, flat(0.0f));
    auto moved = [&body](mm6r::game::MotionInput input) {
        const Vec3 from = body.placement.position;
        input.fly = true;
        stepParty(body, input, movement(), 0.25f, flat(0.0f));
        return glm::length(body.placement.position - from);
    };
    CHECK(moved({.forward = 1.0f, .run = true}) == doctest::Approx(800.0f));
    CHECK(moved({.forward = -1.0f, .run = true}) == doctest::Approx(800.0f));
    CHECK(moved({.strafe = 1.0f, .run = true}) == doctest::Approx(800.0f));
    CHECK(moved({.strafe = -1.0f}) == doctest::Approx(200.0f)); // walking: the walk every way
    CHECK(moved({.forward = 1.0f}) == doctest::Approx(200.0f));
}

TEST_CASE("stepParty in flight: the ways asked for add up to no faster than one, a sphere") {
    PartyBody body;
    stepParty(body, {.fly = true, .rise = 1.0f}, movement(), 1.0f, flat(0.0f));
    const auto moved = [&body](mm6r::game::MotionInput input) {
        const Vec3 from = body.placement.position;
        input.fly = true;
        stepParty(body, input, movement(), 0.25f, flat(0.0f));
        return body.placement.position - from;
    };
    // Up running: as fast as forward running.
    CHECK(moved({.run = true, .rise = 1.0f}).z == doctest::Approx(800.0f));
    // Forward and to the side, forward and up, all three: each as long as one.
    const Vec3 two = moved({.forward = 1.0f, .strafe = 1.0f, .run = true});
    CHECK(glm::length(two) == doctest::Approx(800.0f));
    CHECK(two.z == doctest::Approx(0.0f));
    const Vec3 up = moved({.forward = 1.0f, .run = true, .rise = 1.0f});
    CHECK(glm::length(up) == doctest::Approx(800.0f));
    CHECK(up.z == doctest::Approx(800.0f / std::sqrt(2.0f)));
    CHECK(glm::length(moved({.forward = 1.0f, .strafe = -1.0f, .run = true, .rise = 1.0f})) ==
          doctest::Approx(800.0f));
    // Looking up and rising: still no faster.
    CHECK(glm::length(moved({.forward = 1.0f, .rise = 1.0f, .pitch = kPi / 4.0f})) ==
          doctest::Approx(200.0f));
}
