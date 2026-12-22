#include "mm6r/game/aim.h"

#include <doctest/doctest.h>
#include <glm/ext/scalar_constants.hpp>

#include <array>
#include <cmath>
#include <optional>

using mm6r::Vec3;
using mm6r::game::aimGap;
using mm6r::game::AimRay;
using mm6r::game::AimSight;
using mm6r::game::chooseAim;

namespace {

constexpr float kCone = 0.07f;
constexpr float kHold = 0.14f;

} // namespace

TEST_CASE("aim: the gap is the angle from the cross to the edge of the picture") {
    const AimRay ray{};
    // The cross on it, the middle or the head of one standing tall: none.
    CHECK(aimGap(ray, {1000.0f, 10.0f, 0.0f}, 50.0f, 50.0f) == 0.0f);
    CHECK(aimGap(ray, {1000.0f, 0.0f, -150.0f}, 50.0f, 200.0f) == 0.0f);
    // Off to the side: the angle past its own half width.
    const float gap = aimGap(ray, {1000.0f, -200.0f, 0.0f}, 50.0f, 50.0f);
    CHECK(gap == doctest::Approx(std::atan(150.0f / 1000.0f)).epsilon(1e-4));
    // Off both ways: past its corner.
    CHECK(aimGap(ray, {1000.0f, 200.0f, 140.0f}, 50.0f, 100.0f) ==
          doctest::Approx(std::atan(std::hypot(150.0f, 40.0f) / 1000.0f)).epsilon(1e-4));
    // The same width farther off is nearer to the cross.
    CHECK(aimGap(ray, {4000.0f, -200.0f, 0.0f}, 50.0f, 50.0f) < gap);
    // Behind the eye: as far as can be.
    CHECK(aimGap(ray, {-1000.0f, 0.0f, 0.0f}, 50.0f, 50.0f) == doctest::Approx(glm::pi<float>()));
}

TEST_CASE("aim: of those in the cone the most wounded, all whole the nearest to the cross") {
    // None near enough: none.
    const std::array far{AimSight{.index = 3, .gap = 0.1f, .health = 0.2f}};
    CHECK(chooseAim(far, std::nullopt, kCone, kHold) == std::nullopt);
    // All whole: the nearest to the cross.
    const std::array whole{AimSight{.index = 1, .gap = 0.05f, .health = 1.0f},
                           AimSight{.index = 2, .gap = 0.01f, .health = 1.0f},
                           AimSight{.index = 3, .gap = 0.0f, .health = 1.0f}};
    CHECK(chooseAim(whole, std::nullopt, kCone, kHold) == 3);
    // One wounded: it, though another is on the cross; one out of the cone
    // more wounded still is not.
    const std::array wounded{AimSight{.index = 1, .gap = 0.0f, .health = 1.0f},
                             AimSight{.index = 2, .gap = 0.06f, .health = 0.5f},
                             AimSight{.index = 3, .gap = 0.03f, .health = 0.8f},
                             AimSight{.index = 4, .gap = 0.09f, .health = 0.1f}};
    CHECK(chooseAim(wounded, std::nullopt, kCone, kHold) == 2);
}

TEST_CASE("aim: the one held stays while it is in the wider hold, whoever flits through the cross") {
    const std::array flitting{AimSight{.index = 1, .gap = 0.0f, .health = 0.1f},
                              AimSight{.index = 2, .gap = 0.12f, .health = 1.0f}};
    CHECK(chooseAim(flitting, 2, kCone, kHold) == 2);
    // Out of the hold: the choice is made anew.
    const std::array gone{AimSight{.index = 1, .gap = 0.0f, .health = 1.0f},
                          AimSight{.index = 2, .gap = 0.15f, .health = 0.1f}};
    CHECK(chooseAim(gone, 2, kCone, kHold) == 1);
    // No more seen (slain, hidden, too far): anew.
    const std::array others{AimSight{.index = 1, .gap = 0.02f, .health = 1.0f}};
    CHECK(chooseAim(others, 2, kCone, kHold) == 1);
    CHECK(chooseAim({}, 2, kCone, kHold) == std::nullopt);
}
