#include "mm6r/app/house_screen.h"

#include <doctest/doctest.h>

#include <ostream>

using mm6r::app::coverRect;

TEST_CASE("coverRect fills the frame keeping the proportions, cut at the sides") {
    // A 460x344 interior on a 1920x1080 frame: the width rules.
    const auto wide = coverRect({460, 344}, {1920, 1080});
    CHECK(wide.size.x == doctest::Approx(1920.0f));
    CHECK(wide.size.y == doctest::Approx(344.0f * 1920.0f / 460.0f));
    CHECK(wide.position.x == doctest::Approx(0.0f));
    CHECK(wide.position.y == doctest::Approx((1080.0f - wide.size.y) / 2.0f));
    // On a tall frame the height rules and the sides are cut.
    const auto tall = coverRect({460, 344}, {600, 800});
    CHECK(tall.size.y == doctest::Approx(800.0f));
    CHECK(tall.position.x < 0.0f);
    CHECK(coverRect({0, 0}, {10, 10}).size.x == doctest::Approx(0.0f));
}
