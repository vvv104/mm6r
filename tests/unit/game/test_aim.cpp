#include "mm6r/game/aim.h"

#include <doctest/doctest.h>
#include <glm/ext/scalar_constants.hpp>
#include <glm/geometric.hpp>

#include <array>
#include <cmath>
#include <optional>

using mm6r::Vec3;
using mm6r::game::aimGap;
using mm6r::game::AimRay;
using mm6r::game::AimSight;
using mm6r::game::chooseAim;
using mm6r::game::leadPoint;

namespace {

constexpr float kCone = 0.07f;
constexpr float kHold = 0.14f;
constexpr float kMargin = 0.02f;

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

TEST_CASE("aim: the nearest to the cross, of about as near the most wounded") {
    // None near enough: none.
    const std::array far{AimSight{.index = 3, .gap = 0.1f, .health = 0.2f}};
    CHECK(chooseAim(far, std::nullopt, kCone, kHold, kMargin) == std::nullopt);
    // The nearest, though another in the cone is more wounded.
    const std::array apart{AimSight{.index = 1, .gap = 0.05f, .health = 0.1f},
                           AimSight{.index = 2, .gap = 0.0f, .health = 1.0f}};
    CHECK(chooseAim(apart, std::nullopt, kCone, kHold, kMargin) == 2);
    // About as near: the most wounded; all whole, the nearest.
    const std::array close{AimSight{.index = 1, .gap = 0.0f, .health = 1.0f},
                           AimSight{.index = 2, .gap = 0.01f, .health = 0.5f}};
    CHECK(chooseAim(close, std::nullopt, kCone, kHold, kMargin) == 2);
    const std::array whole{AimSight{.index = 1, .gap = 0.01f, .health = 1.0f},
                           AimSight{.index = 2, .gap = 0.0f, .health = 1.0f}};
    CHECK(chooseAim(whole, std::nullopt, kCone, kHold, kMargin) == 2);
}

TEST_CASE("aim: one with another nearer before its middle is covered") {
    using mm6r::game::AimPicture;
    const Vec3 eye{0.0f, 0.0f, 0.0f};
    const AimPicture far{.centre = {2000.0f, 0.0f, 0.0f}, .halfWidth = 50.0f, .halfHeight = 80.0f};
    const std::array before{
        AimPicture{.centre = {1000.0f, 30.0f, 0.0f}, .halfWidth = 50.0f, .halfHeight = 80.0f}};
    CHECK(mm6r::game::aimCovered(eye, far, before));
    // Beside it, not before its middle; behind it: not covered.
    const std::array beside{
        AimPicture{.centre = {1000.0f, 200.0f, 0.0f}, .halfWidth = 50.0f, .halfHeight = 80.0f}};
    CHECK_FALSE(mm6r::game::aimCovered(eye, far, beside));
    const std::array behind{
        AimPicture{.centre = {3000.0f, 0.0f, 0.0f}, .halfWidth = 50.0f, .halfHeight = 80.0f}};
    CHECK_FALSE(mm6r::game::aimCovered(eye, far, behind));
    // The one held covered gives way; a covered one is never taken.
    const std::array seen{AimSight{.index = 1, .gap = 0.0f, .health = 1.0f, .covered = false},
                          AimSight{.index = 2, .gap = 0.0f, .health = 0.1f, .covered = true}};
    CHECK(chooseAim(seen, 2, kCone, kHold, kMargin) == 1);
    CHECK(chooseAim(seen, std::nullopt, kCone, kHold, kMargin) == 1);
}

TEST_CASE("aim: the one held stays while the cross is about as near to it, else goes to the nearest") {
    // Another a little nearer: still the one held.
    const std::array between{AimSight{.index = 1, .gap = 0.01f, .health = 1.0f},
                             AimSight{.index = 2, .gap = 0.025f, .health = 1.0f}};
    CHECK(chooseAim(between, 2, kCone, kHold, kMargin) == 2);
    // Another nearer but out of the cone does not take it.
    const std::array outOfCone{AimSight{.index = 1, .gap = 0.08f, .health = 1.0f},
                               AimSight{.index = 2, .gap = 0.13f, .health = 1.0f}};
    CHECK(chooseAim(outOfCone, 2, kCone, kHold, kMargin) == 2);
    // Another clearly nearer (the cross on it): it.
    const std::array onOther{AimSight{.index = 1, .gap = 0.0f, .health = 1.0f},
                             AimSight{.index = 2, .gap = 0.03f, .health = 0.1f}};
    CHECK(chooseAim(onOther, 2, kCone, kHold, kMargin) == 1);
    // Alone, held out of the cone while within the hold, then let go.
    const std::array alone{AimSight{.index = 2, .gap = 0.12f, .health = 1.0f}};
    CHECK(chooseAim(alone, 2, kCone, kHold, kMargin) == 2);
    CHECK(chooseAim(alone, std::nullopt, kCone, kHold, kMargin) == std::nullopt);
    const std::array gone{AimSight{.index = 2, .gap = 0.15f, .health = 1.0f}};
    CHECK(chooseAim(gone, 2, kCone, kHold, kMargin) == std::nullopt);
    // No more seen: anew.
    const std::array others{AimSight{.index = 1, .gap = 0.02f, .health = 1.0f}};
    CHECK(chooseAim(others, 2, kCone, kHold, kMargin) == 1);
    CHECK(chooseAim({}, 2, kCone, kHold, kMargin) == std::nullopt);
}

TEST_CASE("aim: a shot is led to meet a monster going on as it goes, once, as it leaves") {
    const Vec3 from(0.0f, 0.0f, 0.0f);
    // Standing still, or no speed: at it.
    CHECK(leadPoint(from, 1000.0f, Vec3(3000.0f, 0.0f, 0.0f), Vec3(0.0f)) == Vec3(3000.0f, 0.0f, 0.0f));
    CHECK(leadPoint(from, 0.0f, Vec3(3000.0f, 0.0f, 0.0f), Vec3(0.0f, 300.0f, 0.0f)) ==
          Vec3(3000.0f, 0.0f, 0.0f));
    // Across the way at 300 a second, 3000 off, the shot at 1000: they meet
    // where both have gone as long.
    const Vec3 at(3000.0f, 0.0f, 0.0f);
    const Vec3 motion(0.0f, 300.0f, 0.0f);
    const Vec3 met = leadPoint(from, 1000.0f, at, motion);
    const float time = glm::length(met - from) / 1000.0f;
    CHECK(met.x == doctest::Approx(3000.0f));
    CHECK(met.y == doctest::Approx(300.0f * time));
    CHECK(time == doctest::Approx(3000.0f / std::sqrt((1000.0f * 1000.0f) - (300.0f * 300.0f))));
    // Coming at the shooter: met sooner, nearer.
    const Vec3 near = leadPoint(from, 1000.0f, at, Vec3(-500.0f, 0.0f, 0.0f));
    CHECK(near.x == doctest::Approx(2000.0f));
    // Faster than the shot and going away: none to meet, at it.
    CHECK(leadPoint(from, 1000.0f, at, Vec3(2000.0f, 0.0f, 0.0f)) == at);
}
