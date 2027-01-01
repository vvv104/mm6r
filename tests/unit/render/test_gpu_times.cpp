#include "mm6r/render/gpu_times.h"

#include <doctest/doctest.h>

#include <array>

using mm6r::render::groupViews;
using mm6r::render::ViewTime;

TEST_CASE("render: groupViews sums the graphics card's time by the kinds of views") {
    // The last scene's copy (0), two squares of the sun's shadows (1, 4), two
    // sides of the fires' (5, 100), the mirrored world (101), the world (102),
    // its sprites (103), its flames (104), smoke (105) and fire balls (106),
    // the scene's copy, the interface and a bar (107, 108, 111), and a view
    // past them all (200), left out.
    constexpr std::array<ViewTime, 15> kViews{{
        {.view = 0, .seconds = 0.5},
        {.view = 1, .seconds = 1.0},
        {.view = 4, .seconds = 2.0},
        {.view = 5, .seconds = 4.0},
        {.view = 100, .seconds = 8.0},
        {.view = 101, .seconds = 16.0},
        {.view = 102, .seconds = 32.0},
        {.view = 103, .seconds = 2048.0},
        {.view = 104, .seconds = 4096.0},
        {.view = 105, .seconds = 8192.0},
        {.view = 106, .seconds = 16384.0},
        {.view = 107, .seconds = 64.0},
        {.view = 108, .seconds = 128.0},
        {.view = 111, .seconds = 256.0},
        {.view = 200, .seconds = 1024.0},
    }};
    const auto times = groupViews(kViews, 6000, 600.0);
    CHECK(times.draws == 6000);
    CHECK(times.total == 600.0);
    CHECK(times.sunShadows == 3.0);
    CHECK(times.fireShadows == 12.0);
    CHECK(times.reflection == 16.0);
    CHECK(times.world == 32.0);
    CHECK(times.sprites == 2048.0);
    CHECK(times.flames == 4096.0);
    CHECK(times.smoke == 8192.0);
    CHECK(times.balls == 16384.0);
    CHECK(times.overlay == 448.5);
}

TEST_CASE("render: groupViews of no views is nothing but the draws and the total") {
    const auto times = groupViews({}, 3, 0.25);
    CHECK(times.draws == 3);
    CHECK(times.total == 0.25);
    CHECK(times.sunShadows == 0.0);
    CHECK(times.fireShadows == 0.0);
    CHECK(times.reflection == 0.0);
    CHECK(times.world == 0.0);
    CHECK(times.sprites == 0.0);
    CHECK(times.flames == 0.0);
    CHECK(times.smoke == 0.0);
    CHECK(times.balls == 0.0);
    CHECK(times.overlay == 0.0);
}
