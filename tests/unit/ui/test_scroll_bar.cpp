#include "mm6r/ui/scroll_bar.h"

#include <doctest/doctest.h>

using mm6r::ui::ScrollBar;

TEST_CASE("A scroll bar is needed only with more than fit") {
    CHECK_FALSE(ScrollBar{.count = 4, .shown = 4, .length = 100.0f, .thumb = 20.0f}.needed());
    CHECK(ScrollBar{.count = 5, .shown = 4, .length = 100.0f, .thumb = 20.0f}.needed());
    const ScrollBar none{.count = 2, .shown = 4, .length = 100.0f, .thumb = 20.0f};
    CHECK(none.last() == 0);
    CHECK(none.moved(3, 1) == 0);
    CHECK(none.thumbTop(1) == 0.0f);
    CHECK(none.firstAt(50.0f) == 0);
}

TEST_CASE("A scroll bar moves within its list, its thumb along its track") {
    const ScrollBar bar{.count = 6, .shown = 4, .length = 100.0f, .thumb = 20.0f};
    CHECK(bar.last() == 2);
    CHECK(bar.moved(0, -1) == 0);
    CHECK(bar.moved(0, 1) == 1);
    CHECK(bar.moved(1, 4) == 2);
    CHECK(bar.moved(9, -1) == 1); // the list grew shorter
    CHECK(bar.thumbTop(0) == 0.0f);
    CHECK(bar.thumbTop(1) == doctest::Approx(40.0f));
    CHECK(bar.thumbTop(2) == doctest::Approx(80.0f));
    CHECK(bar.firstAt(-5.0f) == 0);
    CHECK(bar.firstAt(35.0f) == 1);
    CHECK(bar.firstAt(500.0f) == 2);
}
