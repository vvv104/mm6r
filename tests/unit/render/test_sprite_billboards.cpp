#include "mm6r/render/sprite_billboards.h"

#include <doctest/doctest.h>

#include <ostream>

using mm6r::Vec3;
using mm6r::render::rayBillboard;

TEST_CASE("rayBillboard finds where a ray meets an upright billboard") {
    // A billboard 100 wide and 200 tall, its bottom edge from (0, 500, 0) along +x.
    const Vec3 left(0.0f, 500.0f, 0.0f);
    const Vec3 right(1.0f, 0.0f, 0.0f);
    const auto hit = rayBillboard(left, right, 100.0f, 200.0f, {25.0f, 0.0f, 150.0f}, {0.0f, 1.0f, 0.0f});
    REQUIRE(hit.has_value());
    CHECK(hit->distance == doctest::Approx(500.0f));
    CHECK(hit->uv.x == doctest::Approx(0.25f));
    CHECK(hit->uv.y == doctest::Approx(0.25f)); // from its top
    // Beside it, above it, behind the eye, along it.
    CHECK_FALSE(rayBillboard(left, right, 100.0f, 200.0f, {150.0f, 0.0f, 50.0f}, {0.0f, 1.0f, 0.0f}));
    CHECK_FALSE(rayBillboard(left, right, 100.0f, 200.0f, {50.0f, 0.0f, 250.0f}, {0.0f, 1.0f, 0.0f}));
    CHECK_FALSE(rayBillboard(left, right, 100.0f, 200.0f, {50.0f, 0.0f, 50.0f}, {0.0f, -1.0f, 0.0f}));
    CHECK_FALSE(rayBillboard(left, right, 100.0f, 200.0f, {50.0f, 0.0f, 50.0f}, {1.0f, 0.0f, 0.0f}));
}
