#include "mm6r/render/sprite_billboards.h"

#include <doctest/doctest.h>

#include <cmath>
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

TEST_CASE("outlineStep: the outline's width in the picture's texture coordinates") {
    // A billboard as tall as the view at its depth, half as wide: a pixel
    // of a view 1000 tall is a thousandth of its height, a five hundredth
    // of its width.
    constexpr float kFieldOfView = 1.0f;
    const float tall = 2.0f * 800.0f * std::tan(kFieldOfView / 2.0f);
    const auto step = mm6r::render::outlineStep({tall / 2.0f, tall}, 800.0f, kFieldOfView, 1000.0f, 1.0f);
    CHECK(step.y == doctest::Approx(0.001f));
    CHECK(step.x == doctest::Approx(0.002f));
    // Two pixels twice as wide; twice as far twice as wide again.
    CHECK(mm6r::render::outlineStep({tall / 2.0f, tall}, 800.0f, kFieldOfView, 1000.0f, 2.0f).y ==
          doctest::Approx(0.002f));
    CHECK(mm6r::render::outlineStep({tall / 2.0f, tall}, 1600.0f, kFieldOfView, 1000.0f, 1.0f).y ==
          doctest::Approx(0.002f));
    // Nothing to outline.
    CHECK(mm6r::render::outlineStep({0.0f, tall}, 800.0f, kFieldOfView, 1000.0f, 1.0f).x == 0.0f);
}
