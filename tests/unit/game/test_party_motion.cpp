#include "mm6r/game/party_motion.h"

#include <doctest/doctest.h>

#include <cmath>
#include <numbers>
#include <optional>
#include <ostream>

#include "support/terrain_tiles.h"

using mm6r::Vec3;
using mm6r::game::GroundHeight;
using mm6r::game::MotionInput;
using mm6r::game::PartyBody;
using mm6r::game::stepParty;
using mm6r::game::terrainHeight;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

mm6r::rules::Movement movement() {
    return {.speed = 800.0f, .turnRate = kPi, .eyeHeight = 160.0f, .gravity = 2000.0f, .jumpSpeed = 600.0f};
}

GroundHeight flat(float height) {
    return [height](Vec3) { return std::optional<float>(height); };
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
    const GroundHeight slope = [](Vec3 p) { return std::optional<float>(p.x * 0.5f); }; // gentle, up east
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
    const GroundHeight ledge = [](Vec3 p) { return std::optional<float>(p.x < 10.0f ? 500.0f : 0.0f); };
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
    const GroundHeight none = [](Vec3) { return std::optional<float>(); };
    stepParty(body, {.forward = 1.0f}, movement(), 0.1f, none);
    CHECK(body.onGround);
    CHECK(body.placement.position.z == doctest::Approx(300.0f));
    CHECK(body.placement.position.x == doctest::Approx(80.0f));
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
