#include "mm6r/render/camera.h"

#include <doctest/doctest.h>
#include <glm/ext/scalar_constants.hpp>
#include <glm/geometric.hpp>
#include <glm/vec4.hpp>

#include <cmath>

using mm6r::Vec2;
using mm6r::Vec3;
using mm6r::render::Camera;

namespace {

constexpr float kQuarter = glm::pi<float>() / 2.0f;

void checkVec(const Vec3& actual, const Vec3& expected) {
    CHECK(actual.x == doctest::Approx(expected.x).epsilon(1e-4));
    CHECK(actual.y == doctest::Approx(expected.y).epsilon(1e-4));
    CHECK(actual.z == doctest::Approx(expected.z).epsilon(1e-4));
}

} // namespace

TEST_CASE("render: camera directions follow yaw and pitch") {
    Camera camera;
    checkVec(camera.forward(), {1.0f, 0.0f, 0.0f});
    checkVec(camera.right(), {0.0f, -1.0f, 0.0f});

    camera.turn(kQuarter, 0.0f);
    checkVec(camera.forward(), {0.0f, 1.0f, 0.0f});
    checkVec(camera.right(), {1.0f, 0.0f, 0.0f});

    camera.turn(0.0f, 10.0f); // clamped below straight up
    CHECK(camera.pitch < kQuarter);
    CHECK(camera.forward().z > 0.99f);
    CHECK(camera.right().z == doctest::Approx(0.0f));
}

TEST_CASE("render: the ray through a point of the view") {
    Camera camera;
    camera.turn(0.3f, 0.2f);
    checkVec(camera.through({0.0f, 0.0f}, 1.5f), camera.forward());
    // The right edge of the view is half its width of field off forward.
    const Vec3 edge = camera.through({1.0f, 0.0f}, 1.5f);
    const float half = std::atan(std::tan(camera.fieldOfView / 2.0f) * 1.5f);
    CHECK(glm::dot(edge, camera.forward()) == doctest::Approx(std::cos(half)).epsilon(1e-4));
    CHECK(glm::dot(edge, camera.right()) > 0.0f);
    // The top: up from forward, half the field of view.
    const Vec3 top = camera.through({0.0f, 1.0f}, 1.5f);
    CHECK(glm::dot(top, camera.forward()) ==
          doctest::Approx(std::cos(camera.fieldOfView / 2.0f)).epsilon(1e-4));
    CHECK(top.z > camera.forward().z);
    CHECK(glm::length(top) == doctest::Approx(1.0f));
}

TEST_CASE("render: where a point of the world is in the view, the ray through it the other way") {
    Camera camera;
    camera.position = {100.0f, -50.0f, 30.0f};
    camera.turn(0.3f, 0.2f);
    for (const Vec2 point : {Vec2(0.0f, 0.0f), Vec2(0.5f, -0.25f), Vec2(-1.0f, 1.0f)}) {
        const auto back = camera.onView(camera.position + (camera.through(point, 1.5f) * 700.0f), 1.5f);
        REQUIRE(back);
        CHECK(back->x == doctest::Approx(point.x).epsilon(1e-4));
        CHECK(back->y == doctest::Approx(point.y).epsilon(1e-4));
    }
    CHECK_FALSE(camera.onView(camera.position - (camera.forward() * 10.0f), 1.5f));
}

TEST_CASE("render: camera moves along its axes and the world z") {
    Camera camera;
    camera.position = {100.0f, 0.0f, 50.0f};
    camera.move(10.0f, 2.0f, 3.0f);
    checkVec(camera.position, {110.0f, -2.0f, 53.0f});
}

TEST_CASE("render: camera view puts what it looks at in front") {
    Camera camera;
    camera.position = {0.0f, 0.0f, 100.0f};
    camera.turn(kQuarter, 0.0f); // looking along +y
    const glm::vec4 ahead = camera.view() * glm::vec4(0.0f, 500.0f, 100.0f, 1.0f);
    CHECK(ahead.z == doctest::Approx(-500.0f)); // right-handed view space looks down -z
    CHECK(ahead.x == doctest::Approx(0.0f).epsilon(1e-3));
    const glm::vec4 above = camera.view() * glm::vec4(0.0f, 500.0f, 200.0f, 1.0f);
    CHECK(above.y == doctest::Approx(100.0f)); // world z is up on screen

    const glm::mat4 projection = camera.projection(16.0f / 9.0f, false);
    const glm::vec4 clip = projection * ahead;
    const float depth = clip.z / clip.w;
    CHECK(depth > 0.0f);
    CHECK(depth < 1.0f);
    const glm::vec4 glClip = camera.projection(16.0f / 9.0f, true) * ahead;
    CHECK(glClip.z / glClip.w > -1.0f);
}
