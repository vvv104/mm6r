#include "mm6r/game/picking.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <array>
#include <ostream>
#include <vector>

using mm6r::Vec3;
using mm6r::game::closestOnCylinder;
using mm6r::game::closestOnPolygon;
using mm6r::game::rayCylinder;
using mm6r::game::rayPolygon;

TEST_CASE("rayPolygon finds where a ray meets a polygon from either side") {
    // A square at x = 0, y -100..100, z 0..200.
    const std::array<Vec3, 4> square{Vec3(0, -100, 0), Vec3(0, 100, 0), Vec3(0, 100, 200),
                                     Vec3(0, -100, 200)};
    const Vec3 normal(1, 0, 0);
    CHECK(rayPolygon(square, normal, {300, 0, 100}, {-1, 0, 0}, 1000) == doctest::Approx(300.0f));
    CHECK(rayPolygon(square, normal, {-50, 0, 100}, {1, 0, 0}, 1000) ==
          doctest::Approx(50.0f));                                                        // from behind
    CHECK_FALSE(rayPolygon(square, normal, {300, 0, 100}, {-1, 0, 0}, 200).has_value());  // too far
    CHECK_FALSE(rayPolygon(square, normal, {300, 0, 300}, {-1, 0, 0}, 1000).has_value()); // above
    CHECK_FALSE(rayPolygon(square, normal, {300, 0, 100}, {1, 0, 0}, 1000).has_value());  // away
    CHECK_FALSE(rayPolygon(square, normal, {300, 0, 100}, {0, 1, 0}, 1000).has_value());  // along
}

TEST_CASE("rayCylinder finds where a ray meets an upright cylinder") {
    const Vec3 base(0, 0, 0);
    CHECK(rayCylinder(base, 50, 100, {200, 0, 50}, {-1, 0, 0}, 1000) == doctest::Approx(150.0f));
    CHECK(rayCylinder(base, 50, 100, {0, 0, 300}, {0, 0, -1}, 1000) == doctest::Approx(200.0f)); // the top
    CHECK(rayCylinder(base, 50, 100, {10, 0, 50}, {1, 0, 0}, 1000) == doctest::Approx(0.0f));    // inside
    CHECK_FALSE(rayCylinder(base, 50, 100, {200, 0, 150}, {-1, 0, 0}, 1000).has_value());        // over it
    CHECK_FALSE(rayCylinder(base, 50, 100, {200, 80, 50}, {-1, 0, 0}, 1000).has_value());        // beside it
    CHECK_FALSE(rayCylinder(base, 50, 100, {200, 0, 50}, {-1, 0, 0}, 100).has_value());          // too far
}

TEST_CASE("rayPolygon and closestOnPolygon know a wall whose outline goes along an edge and back") {
    // As a wall of the Abandoned Temple: its lower right corner runs down
    // below it and up again; its left edge is in pieces.
    const std::vector<Vec3> wall{{0, 0, 480},  {0, 0, 64},  {0, 0, 48},   {0, 0, 32},   {0, 400, 32},
                                 {0, 400, 16}, {0, 400, 0}, {0, 400, 16}, {0, 400, 32}, {0, 400, 480}};
    const Vec3 normal(1, 0, 0);
    CHECK(rayPolygon(wall, normal, {300, 200, 100}, {-1, 0, 0}, 1000) == doctest::Approx(300.0f));
    CHECK_FALSE(rayPolygon(wall, normal, {300, 200, 20}, {-1, 0, 0}, 1000).has_value());  // under it
    CHECK_FALSE(rayPolygon(wall, normal, {300, 500, 100}, {-1, 0, 0}, 1000).has_value()); // beside it
    CHECK(glm::length(closestOnPolygon(wall, normal, {50, 200, 100}) - Vec3(0, 200, 100)) < 0.01f);
    // One that is not convex: a corner cut out.
    const std::vector<Vec3> bent{{0, 0, 0},     {0, 200, 0},   {0, 200, 100},
                                 {0, 100, 100}, {0, 100, 200}, {0, 0, 200}};
    CHECK(rayPolygon(bent, normal, {300, 150, 50}, {-1, 0, 0}, 1000) == doctest::Approx(300.0f));
    CHECK(rayPolygon(bent, normal, {300, 50, 150}, {-1, 0, 0}, 1000) == doctest::Approx(300.0f));
    CHECK_FALSE(rayPolygon(bent, normal, {300, 150, 150}, {-1, 0, 0}, 1000).has_value());
}

TEST_CASE("closestOnPolygon: over the polygon the point projected, beside it the nearest edge") {
    const std::array<Vec3, 4> wall{Vec3(0.0f, -100.0f, 0.0f), Vec3(0.0f, 100.0f, 0.0f),
                                   Vec3(0.0f, 100.0f, 200.0f), Vec3(0.0f, -100.0f, 200.0f)};
    const Vec3 normal(1.0f, 0.0f, 0.0f);
    CHECK(closestOnPolygon(wall, normal, Vec3(50.0f, 10.0f, 20.0f)) == Vec3(0.0f, 10.0f, 20.0f));
    CHECK(closestOnPolygon(wall, normal, Vec3(-50.0f, 10.0f, 20.0f)) == Vec3(0.0f, 10.0f, 20.0f));
    CHECK(closestOnPolygon(wall, normal, Vec3(50.0f, 300.0f, 20.0f)) == Vec3(0.0f, 100.0f, 20.0f));
    CHECK(closestOnPolygon(wall, normal, Vec3(50.0f, 300.0f, 500.0f)) == Vec3(0.0f, 100.0f, 200.0f));
}

TEST_CASE("closestOnCylinder: its rim and its height") {
    const Vec3 base(0.0f, 0.0f, 0.0f);
    CHECK(closestOnCylinder(base, 10.0f, 100.0f, Vec3(50.0f, 0.0f, 50.0f)) == Vec3(10.0f, 0.0f, 50.0f));
    CHECK(closestOnCylinder(base, 10.0f, 100.0f, Vec3(0.0f, 50.0f, 300.0f)) == Vec3(0.0f, 10.0f, 100.0f));
    CHECK(closestOnCylinder(base, 10.0f, 100.0f, Vec3(5.0f, 0.0f, 50.0f)) == Vec3(5.0f, 0.0f, 50.0f));
}
