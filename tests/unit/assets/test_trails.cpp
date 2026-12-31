#include "mm6r/assets/trails.h"

#include <doctest/doctest.h>

#include <vector>

using mm6r::Vec3;
using mm6r::assets::leaveTrail;
using mm6r::assets::TrailMark;

TEST_CASE("leaveTrail leaves a mark each `apart` of the way, and drops the old ones") {
    std::vector<TrailMark> marks;
    // A thing flying 1000 units a second along x, 100 frames a second.
    for (int frame = 0; frame <= 100; ++frame) {
        const double seconds = frame / 100.0;
        const std::vector<TrailMark> now{{.at = Vec3(static_cast<float>(frame) * 10.0f, 0.0f, 0.0f),
                                          .born = 0.0,
                                          .sector = 3,
                                          .size = 20.0f,
                                          .fire = 0.6f}};
        leaveTrail(marks, now, seconds, 50.0f, 2.0f);
    }
    // One mark each 50 units of its 1000 (the first at 0).
    CHECK(marks.size() == 21);
    CHECK(marks.front().at.x == doctest::Approx(0.0f));
    CHECK(marks.front().sector == 3);
    CHECK(marks.front().size == doctest::Approx(20.0f));
    CHECK(marks.front().fire == doctest::Approx(0.6f));
    CHECK(marks[1].at.x == doctest::Approx(50.0f));
    CHECK(marks[1].born == doctest::Approx(0.05));

    // Gone: nothing new, the first marks 2 seconds old or more.
    leaveTrail(marks, {}, 2.5, 50.0f, 2.0f);
    for (const auto& mark : marks) {
        CHECK(mark.born > 0.5);
    }
    CHECK(marks.size() == 10); // those born after 0.5

    // Standing still: a mark each quarter second.
    std::vector<TrailMark> still;
    const std::vector<TrailMark> here{{.at = Vec3(0.0f), .born = 0.0, .sector = 0, .size = 1.0f}};
    for (int frame = 0; frame < 100; ++frame) {
        leaveTrail(still, here, frame / 100.0, 50.0f, 5.0f);
    }
    CHECK(still.size() == 4);

    // The time gone back: all dropped.
    leaveTrail(still, {}, 0.0, 50.0f, 5.0f);
    CHECK(still.size() == 1); // born at 0
    leaveTrail(still, {}, -1.0, 50.0f, 5.0f);
    CHECK(still.empty());
}
