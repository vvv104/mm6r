#include "mm6r/game/collision.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <ostream>

#include "support/object_tables.h"

using mm6r::Vec3;
using mm6r::game::Collider;

namespace {

// A wall in the plane x = 100, from y -500 to 500 and z 0 to 300.
Collider wallAtX100() {
    Collider collider;
    const std::array<Vec3, 4> wall{Vec3{100.0f, -500.0f, 0.0f},
                                   {100.0f, 500.0f, 0.0f},
                                   {100.0f, 500.0f, 300.0f},
                                   {100.0f, -500.0f, 300.0f}};
    collider.addFace(wall, {-1.0f, 0.0f, 0.0f});
    return collider;
}

} // namespace

TEST_CASE("Collider sorts faces by their normal") {
    Collider collider;
    const std::array<Vec3, 3> tri{Vec3{0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, {0.0f, 100.0f, 0.0f}};
    collider.addFace(tri, {0.0f, 0.0f, 1.0f});                     // floor
    collider.addFace(tri, {0.0f, 0.3f, 1.0f});                     // a gentle slope: floor
    collider.addFace(tri, {0.0f, 0.0f, -2.0f});                    // ceiling
    collider.addFace(tri, {1.0f, 0.0f, 0.2f});                     // wall
    collider.addFace(std::span(tri).first(2), {0.0f, 0.0f, 1.0f}); // too few points
    CHECK(collider.floorCount() == 2);
    CHECK(collider.wallCount() == 1);
}

TEST_CASE("Collider::floorUnder finds the highest floor not above a height") {
    Collider collider;
    // A bridge deck at z 200 over x, y in 0..400, and a ramp rising east from 0 to 400 over 400..800.
    const std::array<Vec3, 4> deck{
        Vec3{0.0f, 0.0f, 200.0f}, {400.0f, 0.0f, 200.0f}, {400.0f, 400.0f, 200.0f}, {0.0f, 400.0f, 200.0f}};
    collider.addFace(deck, {0.0f, 0.0f, 1.0f});
    const std::array<Vec3, 4> ramp{
        Vec3{400.0f, 0.0f, 0.0f}, {800.0f, 0.0f, 400.0f}, {800.0f, 400.0f, 400.0f}, {400.0f, 400.0f, 0.0f}};
    collider.addFace(ramp, {-1.0f, 0.0f, 1.0f});
    CHECK(collider.floorUnder({200.0f, 200.0f, 0.0f}, 250.0f) == doctest::Approx(200.0f));
    CHECK_FALSE(collider.floorUnder({200.0f, 200.0f, 0.0f}, 150.0f).has_value()); // under the bridge
    CHECK(collider.floorUnder({600.0f, 200.0f, 0.0f}, 1000.0f) == doctest::Approx(200.0f));
    CHECK_FALSE(collider.floorUnder({900.0f, 200.0f, 0.0f}, 1000.0f).has_value());
}

TEST_CASE("Collider::ceilingAbove finds the lowest ceiling not below a height") {
    Collider collider;
    // A flat ceiling at z 300 and, above it, another at 600, over x, y in 0..400.
    for (const float z : {300.0f, 600.0f}) {
        const std::array<Vec3, 4> ceiling{
            Vec3{0.0f, 0.0f, z}, {0.0f, 400.0f, z}, {400.0f, 400.0f, z}, {400.0f, 0.0f, z}};
        collider.addFace(ceiling, {0.0f, 0.0f, -1.0f});
    }
    CHECK(collider.ceilingAbove({200.0f, 200.0f, 0.0f}, 0.0f) == doctest::Approx(300.0f));
    CHECK(collider.ceilingAbove({200.0f, 200.0f, 0.0f}, 350.0f) == doctest::Approx(600.0f));
    CHECK_FALSE(collider.ceilingAbove({200.0f, 200.0f, 0.0f}, 700.0f).has_value());
    CHECK_FALSE(collider.ceilingAbove({500.0f, 200.0f, 0.0f}, 0.0f).has_value());
}

TEST_CASE("Collider::pushOut does not push the party through a wall out of a monster") {
    // A monster against the party at a wall: the party stays on its side.
    Collider collider = wallAtX100();
    collider.setMovers({{.base = {40.0f, 0.0f, 0.0f}, .radius = 40.0f, .height = 100.0f}});
    CHECK(collider.pushOut({90.0f, 0.0f, 0.0f}, 37.0f, 192.0f, 32.0f).x < 100.0f);
}

TEST_CASE("Collider::pushOut holds the party off only the walls of the sectors it is over") {
    // A passage of sector 1, floor at 0 over x -500..500, going through the
    // wall at x 100 of a room of sector 2 below it, floor at -400 over x
    // 100..500 (the Free Haven sewer's): from either side of the wall the
    // party in the passage is not held by it.
    Collider collider;
    const std::array<Vec3, 4> wall{Vec3{100.0f, -500.0f, -400.0f},
                                   {100.0f, 500.0f, -400.0f},
                                   {100.0f, 500.0f, 300.0f},
                                   {100.0f, -500.0f, 300.0f}};
    collider.addFace(wall, {1.0f, 0.0f, 0.0f}, 2);
    const std::array<Vec3, 4> passage{Vec3{-500.0f, -500.0f, 0.0f},
                                      {500.0f, -500.0f, 0.0f},
                                      {500.0f, 500.0f, 0.0f},
                                      {-500.0f, 500.0f, 0.0f}};
    collider.addFace(passage, {0.0f, 0.0f, 1.0f}, 1);
    const std::array<Vec3, 4> room{Vec3{100.0f, -500.0f, -400.0f},
                                   {500.0f, -500.0f, -400.0f},
                                   {500.0f, 500.0f, -400.0f},
                                   {100.0f, 500.0f, -400.0f}};
    collider.addFace(room, {0.0f, 0.0f, 1.0f}, 2);
    for (const float x : {80.0f, 120.0f}) {
        const Vec3 feet{x, 0.0f, 0.0f};
        CHECK(collider.pushOut(feet, 37.0f, 192.0f, 32.0f) == feet);
    }
    // In the room, on its floor, it is held off the wall.
    CHECK(collider.pushOut({120.0f, 0.0f, -400.0f}, 37.0f, 192.0f, 32.0f).x == doctest::Approx(137.0f));
}

TEST_CASE("Collider::ceilingAbove takes the ceiling of the sector whose floor is under the point") {
    // Two sectors over the same x, y in 0..400, as an indoor map may have
    // them: a passage, floor at 0 and ceiling at 300, through a room below,
    // floor at -400 and ceiling at 100 (the Free Haven sewer's).
    Collider collider;
    const auto square = [](float z) {
        return std::array<Vec3, 4>{
            Vec3{0.0f, 0.0f, z}, {0.0f, 400.0f, z}, {400.0f, 400.0f, z}, {400.0f, 0.0f, z}};
    };
    constexpr std::uint16_t kPassage = 1;
    constexpr std::uint16_t kRoom = 2;
    collider.addFace(square(0.0f), {0.0f, 0.0f, 1.0f}, kPassage);
    collider.addFace(square(300.0f), {0.0f, 0.0f, -1.0f}, kPassage);
    collider.addFace(square(-400.0f), {0.0f, 0.0f, 1.0f}, kRoom);
    collider.addFace(square(100.0f), {0.0f, 0.0f, -1.0f}, kRoom);
    CHECK(collider.ceilingAbove({200.0f, 200.0f, 0.0f}, 0.0f) == doctest::Approx(300.0f));
    CHECK(collider.ceilingAbove({200.0f, 200.0f, -400.0f}, -400.0f) == doctest::Approx(100.0f));
    // A face of no sector (a model's, outdoors) is over any.
    collider.addFace(square(200.0f), {0.0f, 0.0f, -1.0f});
    CHECK(collider.ceilingAbove({200.0f, 200.0f, 0.0f}, 0.0f) == doctest::Approx(200.0f));
}

TEST_CASE("Collider::eyeOff keeps an eye off a wall that leans over it") {
    Collider collider;
    // Leaning towards +x by 45 degrees over y -500 to 500: at x = 100 it is 100 high.
    const std::array<Vec3, 4> leaning{
        Vec3{0.0f, -500.0f, 0.0f}, {0.0f, 500.0f, 0.0f}, {400.0f, 500.0f, 400.0f}, {400.0f, -500.0f, 400.0f}};
    collider.addFace(leaning, {1.0f, 0.0f, -1.0f});
    // Two units under it: twelve off it, straight away from it.
    const float down = 2.0f * std::sqrt(2.0f);
    const auto off = collider.eyeOff({100.0f, 0.0f, 100.0f - down}, 12.0f);
    CHECK(off.room == doctest::Approx(12.0f));
    CHECK(off.position.x > 100.0f);
    CHECK((off.position.x - off.position.z) / std::sqrt(2.0f) == doctest::Approx(12.0f));
    // Far enough it stays, and from behind the wall is none.
    const auto far = collider.eyeOff({200.0f, 0.0f, 100.0f}, 12.0f);
    CHECK(far.position == Vec3(200.0f, 0.0f, 100.0f));
    CHECK(far.room == doctest::Approx(12.0f));
    CHECK(collider.eyeOff({100.0f, 0.0f, 103.0f}, 12.0f).room == doctest::Approx(12.0f));
    // Between it and a floor under it, the middle at most.
    const std::array<Vec3, 4> floor{
        Vec3{0.0f, -500.0f, 90.0f}, {400.0f, -500.0f, 90.0f}, {400.0f, 500.0f, 90.0f}, {0.0f, 500.0f, 90.0f}};
    collider.addFace(floor, {0.0f, 0.0f, 1.0f});
    const auto between = collider.eyeOff({100.0f, 0.0f, 98.0f}, 12.0f);
    CHECK(between.room > 1.5f);
    CHECK(between.position.z > 90.0f);
    CHECK(between.position.x > between.position.z);
}

TEST_CASE("Collider::pushOut slides the party along a wall") {
    const Collider collider = wallAtX100();
    // Feet 30 units from the wall with a radius of 40: pushed back to 40.
    const Vec3 pushed = collider.pushOut({70.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f);
    CHECK(pushed.x == doctest::Approx(60.0f));
    CHECK(pushed.y == doctest::Approx(0.0f));
    // On the other side of the wall (of no sector: a model's outdoors) it
    // is pushed the other way.
    CHECK(collider.pushOut({130.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f).x == doctest::Approx(140.0f));
    // Far enough, above it, or beyond its end, nothing happens.
    CHECK(collider.pushOut({50.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f).x == doctest::Approx(50.0f));
    CHECK(collider.pushOut({70.0f, 0.0f, 400.0f}, 40.0f, 192.0f, 32.0f).x == doctest::Approx(70.0f));
    CHECK(collider.pushOut({70.0f, 700.0f, 0.0f}, 40.0f, 192.0f, 32.0f).x == doctest::Approx(70.0f));
    // A low wall, under the step, is stepped over rather than pushed against.
    Collider kerb;
    const std::array<Vec3, 4> low{Vec3{100.0f, -500.0f, 0.0f},
                                  {100.0f, 500.0f, 0.0f},
                                  {100.0f, 500.0f, 20.0f},
                                  {100.0f, -500.0f, 20.0f}};
    kerb.addFace(low, {-1.0f, 0.0f, 0.0f});
    CHECK(kerb.pushOut({70.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f).x == doctest::Approx(70.0f));
}

TEST_CASE(
    "Collider::pushOut steps onto a sill at the top of a steep ramp, measured from the floor at its foot") {
    // As at the door of the Abandoned Temple: a ramp rising north (at 40
    // degrees, a floor however listed) to z 0 at y 0, there a riser 16 high,
    // then the sill.
    Collider collider;
    const std::array<Vec3, 4> ramp{Vec3{-500.0f, -750.0f, -630.0f},
                                   {500.0f, -750.0f, -630.0f},
                                   {500.0f, 0.0f, 0.0f},
                                   {-500.0f, 0.0f, 0.0f}};
    collider.addFace(ramp, glm::normalize(Vec3(0.0f, -84.0f, 100.0f)));
    const std::array<Vec3, 4> riser{
        Vec3{-500.0f, 0.0f, 0.0f}, {500.0f, 0.0f, 0.0f}, {500.0f, 0.0f, 16.0f}, {-500.0f, 0.0f, 16.0f}};
    collider.addFace(riser, {0.0f, -1.0f, 0.0f});
    const std::array<Vec3, 4> sill{
        Vec3{-500.0f, 0.0f, 16.0f}, {500.0f, 0.0f, 16.0f}, {500.0f, 50.0f, 16.0f}, {-500.0f, 50.0f, 16.0f}};
    collider.addFace(sill, {0.0f, 0.0f, 1.0f});
    // On the ramp 20 short of the riser, its top 32.8 over the feet: not held off.
    const float feet = -20.0f * 0.84f;
    CHECK(collider.pushOut({0.0f, -20.0f, feet}, 37.0f, 192.0f, 32.0f).y == doctest::Approx(-20.0f));
    // A strip as low hanging in the air with no floor at its foot holds off.
    Collider strip;
    const std::array<Vec3, 4> high{
        Vec3{-500.0f, 0.0f, 100.0f}, {500.0f, 0.0f, 100.0f}, {500.0f, 0.0f, 116.0f}, {-500.0f, 0.0f, 116.0f}};
    strip.addFace(high, {0.0f, -1.0f, 0.0f});
    CHECK(strip.pushOut({0.0f, -20.0f, 0.0f}, 37.0f, 192.0f, 32.0f).y == doctest::Approx(-37.0f));
}

TEST_CASE("Collider::pushOut holds the party off a wall leaning over it, as off an upright one") {
    // A cave wall: at the floor in x = 100, at z 300 in x = 40, leaning over
    // the party coming from the west.
    Collider collider;
    const std::array<Vec3, 4> wall{Vec3{100.0f, -500.0f, 0.0f},
                                   {40.0f, -500.0f, 300.0f},
                                   {40.0f, 500.0f, 300.0f},
                                   {100.0f, 500.0f, 0.0f}};
    collider.addFace(wall, glm::normalize(Vec3{-300.0f, 0.0f, -60.0f}));
    // Its head, 192 up, would be in it 31.6 units from the wall there (at
    // x 61.6): it is pushed back the radius off.
    const Vec3 pushed = collider.pushOut({30.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f);
    CHECK(pushed.x == doctest::Approx(100.0f - (60.0f * 192.0f / 300.0f) - 40.0f));
    CHECK(pushed.y == doctest::Approx(0.0f));
    // Far enough, nothing happens.
    CHECK(collider.pushOut({0.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f).x == doctest::Approx(0.0f));
}

TEST_CASE(
    "Collider::pushOut holds the feet off the foot of a wall leaning away, which is higher than the step") {
    // A cave wall whose foot, in x = 100, is the nearest of it: at z 300 it
    // is in x 160.
    Collider collider;
    const std::array<Vec3, 4> wall{Vec3{100.0f, -500.0f, 0.0f},
                                   {160.0f, -500.0f, 300.0f},
                                   {160.0f, 500.0f, 300.0f},
                                   {100.0f, 500.0f, 0.0f}};
    collider.addFace(wall, glm::normalize(Vec3{-300.0f, 0.0f, 60.0f}));
    // With a step of 59 (a goblin's radius) the side over it alone would not
    // reach the wall; the feet would stand in its foot.
    const Vec3 pushed = collider.pushOut({70.0f, 0.0f, 0.0f}, 59.0f, 109.0f, 59.0f);
    CHECK(pushed.x == doctest::Approx(100.0f + (60.0f / 300.0f) - 59.0f).epsilon(0.001));
}

TEST_CASE("Collider::slide moves a body freely where nothing is") {
    const Collider collider;
    const Vec3 to = collider.slide({0.0f, 0.0f, 0.0f}, {120.0f, -40.0f, 0.0f}, 30.0f, 100.0f);
    CHECK(to.x == doctest::Approx(120.0f));
    CHECK(to.y == doctest::Approx(-40.0f));
}

TEST_CASE("Collider::slide stops a body at a wall and slides it along one met aslant") {
    const Collider collider = wallAtX100();
    const Vec3 straight = collider.slide({0.0f, 0.0f, 0.0f}, {300.0f, 0.0f, 0.0f}, 30.0f, 100.0f);
    CHECK(straight.x <= 70.0f);
    CHECK(straight.x >= 60.0f);
    const Vec3 aslant = collider.slide({0.0f, 0.0f, 0.0f}, {200.0f, 200.0f, 0.0f}, 30.0f, 100.0f);
    CHECK(aslant.x <= 70.0f);
    CHECK(aslant.y == doctest::Approx(200.0f).epsilon(0.05));
    // A face is met from its front alone.
    const Vec3 behind = collider.slide({200.0f, 0.0f, 0.0f}, {-200.0f, 0.0f, 0.0f}, 30.0f, 100.0f);
    CHECK(behind.x == doctest::Approx(0.0f));
}

TEST_CASE("Collider::slide passes through no wall however far a step goes") {
    const Collider collider = wallAtX100();
    CHECK(collider.slide({0.0f, 0.0f, 0.0f}, {5000.0f, 0.0f, 0.0f}, 20.0f, 100.0f).x < 100.0f);
}

TEST_CASE("Collider::slide rides a body up an edge lower than its radius, not a higher one") {
    // A step at x = 100 of `rise`, its top a floor on to x = 600.
    const auto stepUp = [](float rise) {
        Collider collider;
        const std::array<Vec3, 4> riser{Vec3{100.0f, -500.0f, 0.0f},
                                        {100.0f, 500.0f, 0.0f},
                                        {100.0f, 500.0f, rise},
                                        {100.0f, -500.0f, rise}};
        collider.addFace(riser, {-1.0f, 0.0f, 0.0f});
        const std::array<Vec3, 4> top{Vec3{100.0f, -500.0f, rise},
                                      {600.0f, -500.0f, rise},
                                      {600.0f, 500.0f, rise},
                                      {100.0f, 500.0f, rise}};
        collider.addFace(top, {0.0f, 0.0f, 1.0f});
        return collider;
    };
    CHECK(stepUp(20.0f).slide({0.0f, 0.0f, 0.0f}, {300.0f, 0.0f, 0.0f}, 30.0f, 100.0f).x > 100.0f);
    CHECK(stepUp(45.0f).slide({0.0f, 0.0f, 0.0f}, {300.0f, 0.0f, 0.0f}, 30.0f, 100.0f).x < 100.0f);
}

TEST_CASE("Collider::slide holds a body off the foot of a wall leaning away and under one leaning over it") {
    Collider away;
    const std::array<Vec3, 4> leaningAway{Vec3{100.0f, -500.0f, 0.0f},
                                          {100.0f, 500.0f, 0.0f},
                                          {160.0f, 500.0f, 300.0f},
                                          {160.0f, -500.0f, 300.0f}};
    away.addFace(leaningAway, glm::normalize(Vec3{-300.0f, 0.0f, 60.0f}));
    CHECK(away.slide({0.0f, 0.0f, 0.0f}, {300.0f, 0.0f, 0.0f}, 59.0f, 109.0f).x < 100.0f);
    Collider over;
    const std::array<Vec3, 4> leaningOver{Vec3{160.0f, -500.0f, 0.0f},
                                          {160.0f, 500.0f, 0.0f},
                                          {100.0f, 500.0f, 300.0f},
                                          {100.0f, -500.0f, 300.0f}};
    over.addFace(leaningOver, glm::normalize(Vec3{-300.0f, 0.0f, -60.0f}));
    // Its head meets it at 100 over the feet, where the wall is in x 140.
    CHECK(over.slide({0.0f, 0.0f, 0.0f}, {300.0f, 0.0f, 0.0f}, 30.0f, 100.0f).x < 140.0f);
}

TEST_CASE("Collider::slide stops a body at a decoration's column") {
    Collider collider;
    collider.addCylinder({200.0f, 0.0f, 0.0f}, 20.0f, 100.0f);
    const Vec3 to = collider.slide({0.0f, 0.0f, 0.0f}, {400.0f, 0.0f, 0.0f}, 30.0f, 100.0f);
    CHECK(to.x <= 150.0f);
    CHECK(to.x >= 140.0f);
}

TEST_CASE("Collider::squeeze gives a body through a doorway narrower than it, down to the least radius") {
    // A wall in the plane x = 100 with a doorway 100 wide in y -50..50.
    Collider collider;
    const std::array<Vec3, 4> south{Vec3{100.0f, -500.0f, 0.0f},
                                    {100.0f, -50.0f, 0.0f},
                                    {100.0f, -50.0f, 300.0f},
                                    {100.0f, -500.0f, 300.0f}};
    const std::array<Vec3, 4> north{
        Vec3{100.0f, 50.0f, 0.0f}, {100.0f, 500.0f, 0.0f}, {100.0f, 500.0f, 300.0f}, {100.0f, 50.0f, 300.0f}};
    collider.addFace(south, {-1.0f, 0.0f, 0.0f});
    collider.addFace(north, {-1.0f, 0.0f, 0.0f});
    // The jambs, facing into the doorway, 40 deep.
    const std::array<Vec3, 4> southJamb{Vec3{100.0f, -50.0f, 0.0f},
                                        {140.0f, -50.0f, 0.0f},
                                        {140.0f, -50.0f, 300.0f},
                                        {100.0f, -50.0f, 300.0f}};
    const std::array<Vec3, 4> northJamb{
        Vec3{140.0f, 50.0f, 0.0f}, {100.0f, 50.0f, 0.0f}, {100.0f, 50.0f, 300.0f}, {140.0f, 50.0f, 300.0f}};
    collider.addFace(southJamb, {0.0f, 1.0f, 0.0f});
    collider.addFace(northJamb, {0.0f, -1.0f, 0.0f});

    const auto walk = [&](float radius, float least) {
        Vec3 feet{0.0f, 0.0f, 0.0f};
        for (int step = 0; step < 100; ++step) {
            feet = collider.squeeze(feet, {4.0f, 0.0f, 0.0f}, radius, least, 150.0f);
        }
        return feet;
    };
    // Wider than the doorway: held in its mouth by its whole radius (the
    // ball's middle as far from the edges as its radius).
    CHECK(walk(70.0f, 70.0f).x < 52.0f);
    // Giving down to 37 it goes through, its middle in the doorway's.
    const Vec3 through = walk(70.0f, 37.0f);
    CHECK(through.x > 300.0f);
    CHECK(std::abs(through.y) < 13.0f);
    // Narrower than the least it would give to: held still.
    CHECK(walk(70.0f, 60.0f).x < 100.0f);
    // In the open it keeps its whole radius: off a wall it slides along.
    const Collider wall = wallAtX100();
    const Vec3 along = wall.squeeze({0.0f, 0.0f, 0.0f}, {100.0f, 0.0f, 0.0f}, 70.0f, 37.0f, 150.0f);
    CHECK(along.x <= 30.5f);
    Vec3 pressed = along;
    for (int step = 0; step < 50; ++step) {
        pressed = wall.squeeze(pressed, {4.0f, 0.0f, 0.0f}, 70.0f, 37.0f, 150.0f);
    }
    CHECK(pressed.x <= 30.5f);
}

TEST_CASE("Collider::pushOut rounds the end of a wall") {
    const Collider collider = wallAtX100();
    // Near the end at (100, 500): pushed away from the edge, not the plane.
    const Vec3 pushed = collider.pushOut({100.0f, 520.0f, 0.0f}, 40.0f, 192.0f, 32.0f);
    CHECK(pushed.x == doctest::Approx(100.0f));
    CHECK(pushed.y == doctest::Approx(540.0f));
}

TEST_CASE("Collider::pushOut keeps the party out of cylinders") {
    Collider collider;
    collider.addCylinder({0.0f, 0.0f, 0.0f}, 60.0f, 300.0f); // a tree
    const Vec3 pushed = collider.pushOut({80.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f);
    CHECK(pushed.x == doctest::Approx(100.0f));
    CHECK(collider.pushOut({0.0f, 150.0f, 0.0f}, 40.0f, 192.0f, 32.0f).y == doctest::Approx(150.0f));
    CHECK(collider.pushOut({80.0f, 0.0f, 400.0f}, 40.0f, 192.0f, 32.0f).x ==
          doctest::Approx(80.0f)); // above it
}

TEST_CASE("Collider::outdoor takes the model faces and the decorations with a radius") {
    mm6r::data::OdmMap map;
    mm6r::data::OdmModel hut;
    hut.vertices = {{0, 0, 0}, {512, 0, 0}, {512, 0, 256}, {0, 0, 256}, {512, 512, 0}, {0, 512, 0}};
    mm6r::data::OdmFace wall;
    wall.vertices = {0, 1, 2, 3};
    wall.normal = {0, -65536, 0};
    hut.faces.push_back(wall);
    mm6r::data::OdmFace floor;
    floor.vertices = {0, 1, 4, 5};
    floor.normal = {0, 0, 65536};
    hut.faces.push_back(floor);
    map.models.push_back(hut);

    const auto kinds = mm6r::data::DecorationList::parse(mm6r::test::decorationList({
        {.name = "flower"},                            // no radius: passed through
        {.name = "tree", .height = 300, .radius = 60}, // blocks
        {.name = "party start", .flags = mm6r::data::DecorationDesc::kMarker, .radius = 50},
    }));
    REQUIRE(kinds.ok());
    for (const char* name : {"flower", "tree", "party start", "unknown"}) {
        mm6r::data::BlvDecoration decoration;
        decoration.name = name;
        map.decorations.push_back(decoration);
    }

    const Collider collider = Collider::outdoor(map, kinds.value(), {});
    CHECK(collider.wallCount() == 1);
    CHECK(collider.floorCount() == 1);
    CHECK(collider.cylinderCount() == 1);
}

TEST_CASE("Collider::indoor takes the faces but not the portals, and the decorations and monsters") {
    mm6r::data::BlvMap map;
    // A room corner: a floor at z 0, a wall at y 512, and a portal at x 512.
    const std::vector<Vec3> vertices{{0.0f, 0.0f, 0.0f},    {512.0f, 0.0f, 0.0f},   {512.0f, 512.0f, 0.0f},
                                     {0.0f, 512.0f, 0.0f},  {0.0f, 512.0f, 256.0f}, {512.0f, 512.0f, 256.0f},
                                     {512.0f, 0.0f, 256.0f}};
    mm6r::data::BlvFace floor;
    floor.vertices = {0, 1, 2, 3};
    floor.normal = {0, 0, 65536};
    mm6r::data::BlvFace wall;
    wall.vertices = {3, 2, 5, 4};
    wall.normal = {0, -65536, 0};
    mm6r::data::BlvFace portal;
    portal.vertices = {1, 2, 5, 6};
    portal.normal = {-65536, 0, 0};
    portal.attributes = mm6r::data::BlvFace::kPortal;
    map.faces = {floor, wall, portal};

    const auto kinds = mm6r::data::DecorationList::parse(
        mm6r::test::decorationList({{.name = "column", .height = 300, .radius = 30}}));
    REQUIRE(kinds.ok());
    mm6r::data::BlvDecoration column;
    column.name = "column";
    column.position = {256, 256, 0};
    map.decorations.push_back(column);
    std::vector<mm6r::data::DlvMonster> monsters(1);
    monsters[0].radius = 40;
    monsters[0].height = 150;
    monsters[0].position = {100, 100, 0};

    const Collider collider = Collider::indoor(map, vertices, kinds.value(), monsters);
    CHECK(collider.floorCount() == 1);
    CHECK(collider.wallCount() == 1); // the portal is open
    CHECK(collider.cylinderCount() == 2);
    CHECK(collider.floorUnder({300.0f, 50.0f, 0.0f}, 32.0f) == doctest::Approx(0.0f));
}

TEST_CASE(
    "Collider::placeDecorations stands the columns anew: none for a decoration taken away, by its new kind") {
    const auto kinds = mm6r::data::DecorationList::parse(mm6r::test::decorationList({
        {.name = "bag", .height = 60, .radius = 40},
        {.name = "flower"},
        {.name = "barrel", .height = 80, .radius = 50},
    }));
    REQUIRE(kinds.ok());
    mm6r::data::BlvMap map;
    std::vector<mm6r::data::BlvDecoration> decorations(3);
    decorations[0].name = "bag";
    decorations[0].position = {0, 0, 0};
    decorations[1].name = "bag";
    decorations[1].position = {500, 0, 0};
    decorations[2].name = "flower";
    decorations[2].position = {1000, 0, 0};
    map.decorations = decorations;
    Collider collider = Collider::indoor(map, {}, kinds.value(), {});
    collider.addCylinder({2000.0f, 0.0f, 0.0f}, 30.0f, 100.0f); // not a decoration's: kept
    REQUIRE(collider.cylinderCount() == 3);

    // The first bag taken away; the flower made a barrel.
    collider.placeDecorations(decorations, kinds.value(), {0}, {{2, "barrel"}});
    CHECK(collider.cylinderCount() == 3);
    CHECK(collider.pushOut({30.0f, 0.0f, 0.0f}, 20.0f, 100.0f, 32.0f).x == doctest::Approx(30.0f));
    CHECK(collider.pushOut({530.0f, 0.0f, 0.0f}, 20.0f, 100.0f, 32.0f).x == doctest::Approx(560.0f));
    CHECK(collider.pushOut({1030.0f, 0.0f, 0.0f}, 20.0f, 100.0f, 32.0f).x == doctest::Approx(1070.0f));
    CHECK(collider.pushOut({2030.0f, 0.0f, 0.0f}, 20.0f, 100.0f, 32.0f).x == doctest::Approx(2050.0f));

    // Shown again, the flower a flower.
    collider.placeDecorations(decorations, kinds.value(), {}, {});
    CHECK(collider.cylinderCount() == 3);
    CHECK(collider.pushOut({30.0f, 0.0f, 0.0f}, 20.0f, 100.0f, 32.0f).x == doctest::Approx(60.0f));
}

TEST_CASE(
    "Collider::indoor: a face of a sector's floor list is a floor however steep, steep past 60 degrees") {
    // Two ramps rising north, each a floor of the sector: one at 53 degrees
    // (the entrance of the Abandoned Temple's door), one at 70.
    mm6r::data::BlvMap map;
    map.vertices = {{0, 0, 0},   {100, 0, 0}, {100, 75, 100}, {0, 75, 100},
                    {200, 0, 0}, {300, 0, 0}, {300, 36, 100}, {200, 36, 100}};
    const std::vector<mm6r::Vec3> vertices{
        {0.0f, 0.0f, 0.0f},   {100.0f, 0.0f, 0.0f}, {100.0f, 75.0f, 100.0f}, {0.0f, 75.0f, 100.0f},
        {200.0f, 0.0f, 0.0f}, {300.0f, 0.0f, 0.0f}, {300.0f, 36.0f, 100.0f}, {200.0f, 36.0f, 100.0f}};
    const auto ramp = [](std::uint16_t first, glm::vec3 normal) {
        mm6r::data::BlvFace face;
        face.vertices = {first, static_cast<std::uint16_t>(first + 1), static_cast<std::uint16_t>(first + 2),
                         static_cast<std::uint16_t>(first + 3)};
        normal = glm::normalize(normal);
        face.normal = {static_cast<std::int32_t>(normal.x * 65536.0f),
                       static_cast<std::int32_t>(normal.y * 65536.0f),
                       static_cast<std::int32_t>(normal.z * 65536.0f)};
        face.polygonType = static_cast<std::uint8_t>(mm6r::data::BlvPolygonType::SlopedFloor);
        return face;
    };
    map.faces = {ramp(0, {0.0f, -100.0f, 75.0f}), ramp(4, {0.0f, -100.0f, 36.0f})};
    map.sectors.resize(2);
    map.sectors[1].floors = {0, 1};

    // The exe takes the height of every face of the list (FUN_0045dd10) and
    // pulls the party down a steeper one (FUN_00463a20): the volcano's slope
    // of the Hall of the Fire Lord, at 63 degrees, is stood on and slid down.
    const Collider collider = Collider::indoor(map, vertices, {}, {});
    CHECK(collider.floorCount() == 2);
    CHECK(collider.wallCount() == 0);
    CHECK(collider.floorUnder({50.0f, 30.0f, 0.0f}, 100.0f) == doctest::Approx(40.0f).epsilon(0.01));
    const auto gentle = collider.groundUnder({50.0f, 30.0f, 0.0f}, 100.0f);
    REQUIRE(gentle.has_value());
    CHECK_FALSE(gentle->steep);
    const auto steep = collider.groundUnder({250.0f, 18.0f, 0.0f}, 100.0f);
    REQUIRE(steep.has_value());
    CHECK(steep->height == doctest::Approx(50.0f).epsilon(0.01));
    CHECK(steep->steep);
    CHECK(steep->normal.y < 0.0f);
    CHECK(glm::length(steep->normal) == doctest::Approx(1.0f));
    // Not in a floor list, a face as steep as the first is a wall.
    map.sectors[1].floors.clear();
    CHECK(Collider::indoor(map, vertices, {}, {}).floorCount() == 0);
}

TEST_CASE("Collider::pushOut: the walls of a shaft with an open bottom hold off the party falling in it") {
    // As the pits of the Hall of the Fire Lord: a shaft (sector 2) whose
    // bottom is a portal at z -400 into a room (sector 1) with its floor at
    // -500. Over the shaft the floor under the party is the room's; the
    // shaft's wall at x 0 still holds it off.
    mm6r::data::BlvMap map;
    map.vertices = {{0, -200, -400},    {0, 200, -400},    {0, 200, 0},      {0, -200, 0},
                    {0, -200, -400},    {400, -200, -400}, {400, 200, -400}, {0, 200, -400},
                    {-400, -400, -500}, {600, -400, -500}, {600, 400, -500}, {-400, 400, -500}};
    std::vector<mm6r::Vec3> vertices;
    for (const auto& v : map.vertices) {
        vertices.emplace_back(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
    }
    mm6r::data::BlvFace wall;
    wall.vertices = {0, 1, 2, 3};
    wall.normal = {65536, 0, 0};
    wall.sector = 2;
    mm6r::data::BlvFace bottom;
    bottom.vertices = {4, 5, 6, 7};
    bottom.normal = {0, 0, 65536};
    bottom.attributes = mm6r::data::BlvFace::kPortal;
    bottom.sector = 2;
    bottom.backSector = 1;
    mm6r::data::BlvFace floor;
    floor.vertices = {8, 9, 10, 11};
    floor.normal = {0, 0, 65536};
    floor.sector = 1;
    map.faces = {wall, bottom, floor};
    map.sectors.resize(3);
    map.sectors[1].floors = {2};
    map.sectors[1].portals = {1};
    map.sectors[2].portals = {1};

    const Collider collider = Collider::indoor(map, vertices, {}, {});
    REQUIRE(collider.wallCount() == 1);
    CHECK(collider.floorUnder({20.0f, 0.0f, -200.0f}, -168.0f) == doctest::Approx(-500.0f));
    const Vec3 pushed = collider.pushOut({20.0f, 0.0f, -200.0f}, 37.0f, 161.0f, 32.0f);
    CHECK(pushed.x == doctest::Approx(37.0f));
    // Below the shaft, in the room, the shaft's wall is not there.
    CHECK(collider.pushOut({20.0f, 0.0f, -499.0f}, 37.0f, 60.0f, 32.0f).x == doctest::Approx(20.0f));
}

TEST_CASE("Collider::outdoor makes the monsters and people of the map cylinders on the ground") {
    mm6r::data::OdmMap map;
    map.heights.assign(mm6r::data::kOdmCells * mm6r::data::kOdmCells, 5); // terrain at 160
    std::vector<mm6r::data::DlvMonster> monsters(2);
    monsters[0].radius = 50;
    monsters[0].height = 180;
    monsters[0].position = {1000, 0, 0};   // stored under the ground
    monsters[1].position = {2000, 0, 160}; // no radius: left out

    const Collider collider = Collider::outdoor(map, mm6r::data::DecorationList{}, monsters);
    CHECK(collider.cylinderCount() == 1);
    // Standing on the terrain, it blocks a party walking there.
    const Vec3 pushed = collider.pushOut({1060.0f, 0.0f, 160.0f}, 40.0f, 192.0f, 32.0f);
    CHECK(pushed.x == doctest::Approx(1090.0f));
}

TEST_CASE("Collider::pushOut keeps the party out of the movers as they are set, unless asked not to") {
    Collider collider;
    collider.setMovers({{.base = {0.0f, 0.0f, 0.0f}, .radius = 30.0f, .height = 150.0f}});
    CHECK(collider.pushOut({50.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f).x == doctest::Approx(70.0f));
    CHECK(collider.pushOut({50.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f, false).x == doctest::Approx(50.0f));
    // Moved away, it no longer blocks there.
    collider.setMovers({{.base = {500.0f, 0.0f, 0.0f}, .radius = 30.0f, .height = 150.0f}});
    CHECK(collider.pushOut({50.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f).x == doctest::Approx(50.0f));
    CHECK(collider.movers().size() == 1);
}

TEST_CASE("Collider::walksInto: towards a mover it touches the party is stopped, away it goes, as the exe") {
    Collider collider;
    collider.setMovers({{.base = {0.0f, 0.0f, 0.0f}, .radius = 30.0f, .height = 150.0f}});
    // Touching at x = 70: straight at it, and along it but a little in.
    CHECK(collider.walksInto({70.0f, 0.0f, 0.0f}, {60.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f));
    CHECK(collider.walksInto({70.0f, 0.0f, 0.0f}, {69.0f, 10.0f, 0.0f}, 40.0f, 192.0f, 32.0f));
    // Away, and along it a little out.
    CHECK_FALSE(collider.walksInto({70.0f, 0.0f, 0.0f}, {80.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f));
    CHECK_FALSE(collider.walksInto({70.0f, 0.0f, 0.0f}, {70.0f, 10.0f, 0.0f}, 40.0f, 192.0f, 32.0f));
    // Far from it; above it.
    CHECK_FALSE(collider.walksInto({300.0f, 0.0f, 0.0f}, {290.0f, 0.0f, 0.0f}, 40.0f, 192.0f, 32.0f));
    CHECK_FALSE(collider.walksInto({70.0f, 0.0f, 200.0f}, {60.0f, 0.0f, 200.0f}, 40.0f, 192.0f, 32.0f));
}

TEST_CASE("Collider::clear tells whether a wall stands between two points") {
    const Collider collider = wallAtX100();
    CHECK_FALSE(collider.clear({0.0f, 0.0f, 50.0f}, {200.0f, 0.0f, 50.0f}));
    CHECK(collider.clear({0.0f, 0.0f, 50.0f}, {90.0f, 0.0f, 50.0f}));
    CHECK(collider.clear({0.0f, 0.0f, 400.0f}, {200.0f, 0.0f, 400.0f})); // over it
    CHECK(collider.clear({0.0f, 0.0f, 50.0f}, {0.0f, 0.0f, 50.0f}));
}

TEST_CASE("Collider::clear finds a small wall far along a long line, at any slant, in either direction") {
    // A post 20 units wide about (3072, 3072), and one beside the line.
    Collider collider;
    const auto post = [&collider](float x, float y) {
        const std::array<Vec3, 4> wall{Vec3{x, y - 10.0f, 0.0f}, Vec3{x, y + 10.0f, 0.0f},
                                       Vec3{x, y + 10.0f, 300.0f}, Vec3{x, y - 10.0f, 300.0f}};
        collider.addFace(wall, {-1.0f, 0.0f, 0.0f});
    };
    post(3072.0f, 3072.0f);
    post(1000.0f, 6000.0f);
    // Through a corner of the grid's cells, straight at the post.
    CHECK_FALSE(collider.clear({0.0f, 0.0f, 50.0f}, {6144.0f, 6144.0f, 50.0f}));
    CHECK_FALSE(collider.clear({6144.0f, 6144.0f, 50.0f}, {0.0f, 0.0f, 50.0f}));
    CHECK_FALSE(collider.clear({-5000.0f, 3072.0f, 50.0f}, {9000.0f, 3072.0f, 50.0f}));
    CHECK_FALSE(collider.clear({0.0f, 1024.0f, 50.0f}, {6144.0f, 5120.0f, 50.0f}));
    // Past it.
    CHECK(collider.clear({0.0f, 0.0f, 50.0f}, {6144.0f, 6200.0f, 50.0f}));
    CHECK(collider.clear({0.0f, 0.0f, 50.0f}, {3000.0f, 3000.0f, 50.0f}));
    CHECK(collider.clear({3100.0f, -9000.0f, 50.0f}, {3100.0f, 9000.0f, 50.0f}));
}
