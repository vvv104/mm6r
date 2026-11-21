#include "mm6r/game/party_motion.h"

#include <doctest/doctest.h>

#include <algorithm>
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
using mm6r::game::terrainSteeperThan;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

mm6r::rules::Movement movement() {
    return {.speed = 800.0f,
            .turnRate = kPi,
            .eyeHeight = 160.0f,
            .gravity = 2000.0f,
            .jumpSpeed = 600.0f,
            .radius = 40.0f,
            .height = 192.0f,
            .stepHeight = 32.0f,
            .maxSlope = kPi / 4.0f};
}

Surroundings ground(const std::function<float(Vec3)>& height, const std::function<bool(Vec3)>& steep = {}) {
    return {.ground = [height, steep](Vec3 p) -> std::optional<Ground> {
                return Ground{.height = height(p), .steep = steep && steep(p), .water = false};
            },
            .pushOut = {},
            .ceiling = {}};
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

TEST_CASE("stepParty is no faster diagonally") {
    PartyBody body;
    stepParty(body, {.forward = 1.0f, .strafe = 1.0f}, movement(), 1.0f, flat(0.0f));
    const float distance = std::hypot(body.placement.position.x, body.placement.position.y);
    CHECK(distance == doctest::Approx(800.0f));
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
    // A fall of 500 under 2000 units/s^2 lands at about sqrt(2 * 2000 * 500) = 1414 units/s.
    CHECK(landed == doctest::Approx(1414.0f).epsilon(0.05));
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
}

TEST_CASE("stepParty keeps its height where no ground is known") {
    PartyBody body;
    body.placement.position = {0.0f, 0.0f, 300.0f};
    const Surroundings none{
        .ground = [](Vec3) { return std::optional<Ground>(); }, .pushOut = {}, .ceiling = {}};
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

TEST_CASE("stepParty cannot walk up a slope that is too steep, but can walk down it") {
    PartyBody body;
    const auto cliff = ground([](Vec3 p) { return std::max(0.0f, (p.x - 50.0f) * 2.0f); },
                              [](Vec3 p) { return p.x > 50.0f; });
    for (int i = 0; i < 20; ++i) {
        stepParty(body, {.forward = 1.0f}, movement(), 0.02f, cliff);
    }
    CHECK(body.placement.position.x <= 51.0f);
    CHECK(body.placement.position.z < 5.0f);

    PartyBody top;
    top.placement.position = {200.0f, 0.0f, 300.0f};
    top.placement.yaw = kPi; // west, downhill
    stepParty(top, {.forward = 1.0f}, movement(), 0.02f, cliff);
    CHECK(top.placement.position.x < 200.0f);
}

TEST_CASE("stepParty is stopped at the edge of water unless it jumps") {
    // Water east of x = 50, at the same height as the shore.
    const Surroundings shore{.ground = [](Vec3 p) -> std::optional<Ground> {
                                 return Ground{.height = 0.0f, .steep = false, .water = p.x > 50.0f};
                             },
                             .pushOut = {},
                             .ceiling = {}};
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

TEST_CASE("stepParty is pushed out of walls") {
    PartyBody body;
    Surroundings walled = flat(0.0f);
    walled.pushOut = [](Vec3 feet) { return Vec3(std::min(feet.x, 60.0f), feet.y, feet.z); };
    stepParty(body, {.forward = 1.0f, .strafe = -1.0f}, movement(), 0.5f, walled); // north-east, into x = 60
    CHECK(body.placement.position.x == doctest::Approx(60.0f));
    CHECK(body.placement.position.y > 200.0f); // slid along the wall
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

TEST_CASE("terrainSteeperThan measures the triangle under a point") {
    auto map = mm6r::test::terrainOf(0);
    // Raising the centre corner by 320 over a cell of 512 makes a slope of about 32 degrees.
    map.heights[(64 * mm6r::data::kOdmCells) + 64] = 10;
    CHECK(terrainSteeperThan(map, {384.0f, -128.0f, 0.0f}, kPi / 8.0f)); // steeper than 22.5
    CHECK_FALSE(terrainSteeperThan(map, {384.0f, -128.0f, 0.0f}, kPi / 4.0f));
    CHECK_FALSE(terrainSteeperThan(map, {5000.0f, 5000.0f, 0.0f}, 0.1f)); // flat
    CHECK_FALSE(terrainSteeperThan(mm6r::data::OdmMap{}, Vec3(0.0f), 0.1f));
}

TEST_CASE("terrainSteeperThan judges the very triangle a point is in, up to its edge") {
    auto map = mm6r::test::terrainOf(0);
    // Raising the south-west corner of cell (64, 64) makes its south-west triangle steep and
    // leaves the north-east one flat.
    map.heights[(65 * mm6r::data::kOdmCells) + 64] = 20;
    // Half a unit inside the steep triangle, next to the diagonal.
    CHECK(terrainSteeperThan(map, {256.0f, -256.5f, 0.0f}, kPi / 4.0f));
    CHECK_FALSE(terrainSteeperThan(map, {256.5f, -256.0f, 0.0f}, kPi / 4.0f));
}
