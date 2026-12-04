#include "mm6r/app/frame_meter.h"

#include <doctest/doctest.h>

using mm6r::app::FrameMeter;
using mm6r::app::FrameTimes;

TEST_CASE("FrameMeter: a line of the rate and the parts' means once a span is over") {
    FrameMeter meter(0.5);
    CHECK(meter.line().empty());
    CHECK(meter.rate() == 0.0);
    // 20 frames of 20 ms: 0.4 s, the span not over.
    for (int i = 0; i < 20; ++i) {
        CHECK_FALSE(meter.add({.total = 0.020,
                               .update = 0.004,
                               .steps = 0.003,
                               .stepCount = 1,
                               .draw = 0.006,
                               .present = 0.010}));
    }
    // 5 more, one of them 60 ms: 0.54 s over 25 frames.
    for (int i = 0; i < 4; ++i) {
        CHECK_FALSE(meter.add({.total = 0.020,
                               .update = 0.004,
                               .steps = 0.003,
                               .stepCount = 1,
                               .draw = 0.006,
                               .present = 0.010}));
    }
    CHECK(meter.add(
        {.total = 0.060, .update = 0.044, .steps = 0.043, .stepCount = 6, .draw = 0.006, .present = 0.010}));
    CHECK(
        meter.line() ==
        "46 fps  frame 21.6 ms (longest 60.0)  update 5.6 (steps 4.6: 1.2 a frame)  draw 6.0  present 10.0");
    CHECK(meter.rate() == doctest::Approx(25.0 / 0.54));
    // The next span starts anew (lengths a binary fraction holds exactly).
    constexpr FrameTimes kSlow{.total = 0.0625,
                               .update = 0.0078125,
                               .steps = 0.00390625,
                               .stepCount = 2,
                               .draw = 0.0390625,
                               .present = 0.0146484375};
    for (int i = 0; i < 7; ++i) {
        CHECK_FALSE(meter.add(kSlow));
    }
    CHECK(meter.add(kSlow));
    CHECK(
        meter.line() ==
        "16 fps  frame 62.5 ms (longest 62.5)  update 7.8 (steps 3.9: 2.0 a frame)  draw 39.1  present 14.6");
}
