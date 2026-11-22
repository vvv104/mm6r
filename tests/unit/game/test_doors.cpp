#include "mm6r/data/lod_archive.h"
#include "mm6r/data/map_files.h"
#include "mm6r/game/collision.h"
#include "mm6r/game/doors.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <ostream>

#include "support/data_path.h"

using mm6r::Vec3;
using mm6r::game::Doors;
using mm6r::game::DoorState;
using mm6r::game::faceAlongRay;

namespace {

// A portcullis: a square face of 4 vertices at x = 0, from y -100..100 and z 0..200, rising 150 when open
// at 100 units per second; face 1 is a floor that does not move.
struct Gate {
    mm6r::data::BlvMap map;
    mm6r::data::DlvMap state;

    Gate() {
        for (const auto& v : {std::array<std::int16_t, 3>{0, -100, 0},
                              {0, 100, 0},
                              {0, 100, 200},
                              {0, -100, 200},
                              {-500, -500, 0},
                              {500, -500, 0},
                              {500, 500, 0}}) {
            mm6r::data::BlvVertex vertex;
            vertex.x = v[0];
            vertex.y = v[1];
            vertex.z = v[2];
            map.vertices.push_back(vertex);
        }
        mm6r::data::BlvFace gate;
        gate.vertices = {0, 1, 2, 3};
        gate.normal = {65536, 0, 0};
        mm6r::data::BlvFace floor;
        floor.vertices = {4, 5, 6};
        floor.normal = {0, 0, 65536};
        map.faces = {gate, floor};

        mm6r::data::DlvDoor door;
        door.direction = {0, 0, 65536};
        door.moveLength = 150;
        door.openSpeed = 100;
        door.closeSpeed = 50;
        door.vertices = {0, 1, 2, 3};
        door.faces = {0};
        for (const auto id : door.vertices) {
            door.xOffsets.push_back(map.vertices[id].x);
            door.yOffsets.push_back(map.vertices[id].y);
            door.zOffsets.push_back(map.vertices[id].z);
        }
        state.doors.push_back(door);
    }
};

} // namespace

TEST_CASE("Doors open along their direction at their speed and close again") {
    const Gate gate;
    Doors doors(gate.map, gate.state);
    REQUIRE(doors.count() == 1);
    CHECK(doors.state(0) == DoorState::Closed);
    CHECK(doors.vertices()[2].z == doctest::Approx(200.0f));
    CHECK(doors.doorOfFace(0) == 0u);
    CHECK_FALSE(doors.doorOfFace(1).has_value());

    CHECK_FALSE(doors.update(1.0f)); // nothing moves while closed
    doors.toggle(0);
    CHECK(doors.state(0) == DoorState::Opening);
    CHECK(doors.moving());
    CHECK(doors.update(0.5f));
    CHECK(doors.vertices()[0].z == doctest::Approx(50.0f));
    CHECK(doors.vertices()[2].z == doctest::Approx(250.0f));
    CHECK(doors.vertices()[4].z == doctest::Approx(0.0f)); // not a door vertex
    doors.update(2.0f);
    CHECK(doors.state(0) == DoorState::Open);
    CHECK(doors.vertices()[0].z == doctest::Approx(150.0f));
    CHECK_FALSE(doors.moving());

    doors.toggle(0); // closes at 50 per second
    doors.update(1.0f);
    CHECK(doors.state(0) == DoorState::Closing);
    CHECK(doors.vertices()[0].z == doctest::Approx(100.0f));
    doors.toggle(0); // turns back while closing
    CHECK(doors.state(0) == DoorState::Opening);
    doors.toggle(0);
    doors.update(10.0f);
    CHECK(doors.state(0) == DoorState::Closed);
    CHECK(doors.vertices()[0].z == doctest::Approx(0.0f));
}

TEST_CASE("Doors open and close by the id the map's events use") {
    Gate gate;
    gate.state.doors[0].id = 7;
    Doors doors(gate.map, gate.state);
    CHECK(doors.doorWithId(7) == 0u);
    CHECK_FALSE(doors.doorWithId(8).has_value());

    doors.close(0); // already closed
    CHECK(doors.state(0) == DoorState::Closed);
    doors.open(0);
    CHECK(doors.state(0) == DoorState::Opening);
    doors.open(0); // keeps opening
    CHECK(doors.state(0) == DoorState::Opening);
    doors.update(10.0f);
    doors.open(0); // stays open
    CHECK(doors.state(0) == DoorState::Open);
    doors.close(0);
    CHECK(doors.state(0) == DoorState::Closing);
}

TEST_CASE("Doors::textureShifts carries the leaf's texture and keeps the frame's") {
    Gate gate;
    // A frame face sharing two of the gate's vertices, and the gate listed twice as stored.
    auto frame = gate.map.faces[0];
    frame.vertices = {0, 1, 4};
    gate.map.faces.push_back(frame);
    auto leaf = frame;
    leaf.vertices = {2, 3, 5};
    leaf.attributes = mm6r::data::BlvFace::kTextureMovesWithDoor;
    gate.map.faces.push_back(leaf);
    gate.state.doors[0].faces = {0, 0, 2, 2, 3};
    Doors doors(gate.map, gate.state);
    doors.toggle(0);
    doors.update(1.0f); // 100 up
    const auto shifts = doors.textureShifts();
    REQUIRE(shifts.size() == 3);
    CHECK(shifts[0].face == 0); // all its vertices move
    CHECK(shifts[0].shift.z == doctest::Approx(100.0f));
    CHECK(shifts[1].face == 2); // the frame
    CHECK(shifts[1].shift.z == doctest::Approx(0.0f));
    CHECK(shifts[2].face == 3); // marked as a leaf
    CHECK(shifts[2].shift.z == doctest::Approx(100.0f));
}

TEST_CASE("Doors::movedFaces names the faces the last update moved") {
    const Gate gate;
    Doors doors(gate.map, gate.state);
    doors.update(1.0f);
    CHECK(doors.movedFaces().empty());
    doors.toggle(0);
    doors.update(0.5f);
    REQUIRE(doors.movedFaces().size() == 1);
    CHECK(doors.movedFaces()[0] == 0u);
    doors.update(5.0f); // reaches the open place
    doors.update(1.0f); // nothing moves any more
    CHECK(doors.movedFaces().empty());
}

TEST_CASE("Collider::moveFaces moves an indoor face as building it again would") {
    const Gate gate;
    Doors doors(gate.map, gate.state);
    auto collider = mm6r::game::Collider::indoor(gate.map, doors.vertices(), {}, {});
    // The closed gate blocks a party walking at it.
    CHECK(collider.pushOut({30.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f).x == doctest::Approx(40.0f));
    doors.toggle(0);
    doors.update(10.0f); // open: lifted 150, its bottom above a step but below the party's top
    collider.moveFaces(gate.map, doors.vertices(), doors.movedFaces());
    const auto rebuilt = mm6r::game::Collider::indoor(gate.map, doors.vertices(), {}, {});
    for (const float z : {0.0f, 100.0f, 200.0f}) {
        CHECK(collider.pushOut({30.0f, 0.0f, z}, 40.0f, 192.0f, 32.0f).x ==
              doctest::Approx(rebuilt.pushOut({30.0f, 0.0f, z}, 40.0f, 192.0f, 32.0f).x));
    }
    // Lifted above the party's head, it no longer blocks.
    CHECK(collider.pushOut({30.0f, 0.0f, -200.0f}, 40.0f, 192.0f, 32.0f).x == doctest::Approx(30.0f));
}

TEST_CASE("Doors that start in state 2 start open") {
    Gate gate;
    gate.state.doors[0].state = 2;
    const Doors doors(gate.map, gate.state);
    CHECK(doors.state(0) == DoorState::Open);
    CHECK(doors.vertices()[0].z == doctest::Approx(150.0f));
}

TEST_CASE("game: the sliding leaves of Goblinwatch's coded gate carry their texture" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto games = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "games.lod");
    REQUIRE(games.ok());
    const auto map = mm6r::data::loadIndoorMap(games.value(), "d01");
    REQUIRE(map.ok());
    Doors doors(map.value().geometry, map.value().state);
    // Door 49 slides one leaf of the gate sideways: face 2023 is a side of the
    // leaf that shrinks into the wall, face 2090 the floor of its frame.
    constexpr std::size_t kDoor = 49;
    REQUIRE(doors.count() > kDoor);
    doors.toggle(kDoor);
    doors.update(1.0f);
    float leaf = 0.0f;
    float frame = -1.0f;
    for (const auto& moved : doors.textureShifts()) {
        if (moved.face == 2023) {
            leaf = glm::length(moved.shift);
        } else if (moved.face == 2090) {
            frame = glm::length(moved.shift);
        }
    }
    CHECK(leaf > 0.0f);
    CHECK(frame == doctest::Approx(0.0f));
}

TEST_CASE("faceAlongRay finds the first face a ray meets within reach") {
    const Gate gate;
    const Doors doors(gate.map, gate.state);
    // From x = 300 looking west at the gate.
    CHECK(faceAlongRay(gate.map, doors.vertices(), {300.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 400.0f) ==
          0u);
    CHECK_FALSE(faceAlongRay(gate.map, doors.vertices(), {300.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 200.0f)
                    .has_value()); // out of reach
    CHECK_FALSE(
        faceAlongRay(gate.map, doors.vertices(), {300.0f, 300.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 400.0f)
            .has_value()); // passes beside it
    // Looking down, the floor.
    CHECK(faceAlongRay(gate.map, doors.vertices(), {300.0f, 300.0f, 100.0f}, {0.0f, 0.0f, -1.0f}, 400.0f) ==
          1u);
    // A portal is seen through.
    auto portal = gate.map;
    portal.faces[0].attributes = mm6r::data::BlvFace::kPortal;
    CHECK_FALSE(faceAlongRay(portal, doors.vertices(), {300.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 400.0f)
                    .has_value());
}
