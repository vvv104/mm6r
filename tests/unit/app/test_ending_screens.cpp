#include "mm6r/app/ending_screens.h"

#include <doctest/doctest.h>

using mm6r::app::EndingFlow;

TEST_CASE("EndingFlow: the videos one after another, then the picture five seconds at least") {
    EndingFlow flow(2);
    CHECK(flow.showsVideo());
    flow.update(100.0f);
    flow.press(); // a video takes no key here
    CHECK_FALSE(flow.done());
    flow.videoEnded();
    CHECK(flow.video() == 1);
    CHECK(flow.showsVideo());
    flow.videoEnded();
    CHECK_FALSE(flow.showsVideo());
    flow.update(4.9f);
    flow.press();
    CHECK_FALSE(flow.done());
    flow.update(0.2f);
    CHECK_FALSE(flow.done());
    flow.press();
    CHECK(flow.done());
}
