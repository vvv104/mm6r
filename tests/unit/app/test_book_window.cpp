#include "mm6r/app/book_window.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <ostream>
#include <string>
#include <string_view>
#include <vector>

using mm6r::Vec2;
using mm6r::Vec3;
using mm6r::app::MapView;

namespace {

const mm6r::rules::Exploration kRules{.cell = 512.0f, .cells = 88, .full = {}, .partial = {}};

} // namespace

TEST_CASE("gridPoint puts the party where the original's book of the map draws it") {
    // Measured: the party at -9728, -11319 drawn at 75.5, 199 of the widest
    // view (3 pixels a cell).
    const auto at = mm6r::app::gridPoint(Vec3(-9728.0f, -11319.0f, 160.0f), kRules);
    CHECK(at.x * 3.0f == doctest::Approx(75.5f).epsilon(0.01));
    CHECK(at.y * 3.0f == doctest::Approx(199.0f).epsilon(0.01));
    CHECK(mm6r::app::gridPoint(Vec3(0.0f), kRules) == Vec2(44.0f, 44.0f));
}

TEST_CASE("MapView opens as near as it was left, about the party, outdoors and in") {
    MapView view;
    view.open({60.0f, 30.0f}, 88, false);
    CHECK(view.zoom == 0);
    CHECK(view.middle == Vec2(44.0f)); // the whole grid
    view.zoomBy(2, {60.0f, 30.0f}, 88);
    view.scroll({3, 0}, 88);
    view.open({50.0f, 40.0f}, 88, false);
    CHECK(view.zoom == 2);
    CHECK(view.middle == Vec2(50.0f, 40.0f)); // about the party, not where it was scrolled
    view.open({10.0f, 5.0f}, 88, true);
    CHECK(view.zoom == 2);
    CHECK(view.free);
    CHECK(view.middle == Vec2(10.0f, 5.0f));
    view.zoomBy(-2, {10.0f, 5.0f}, 88);
    view.open({20.0f, 25.0f}, 88, true);
    CHECK(view.zoom == 0);
    CHECK(view.middle == Vec2(20.0f, 25.0f));
}

TEST_CASE("MapView indoors opens at the widest about the party, zooms about it and scrolls freely") {
    MapView view;
    view.centre({70.0f, 20.0f});
    CHECK(view.free);
    CHECK(view.zoom == 0);
    CHECK(view.middle == Vec2(70.0f, 20.0f));
    view.scroll({1, -1}, 88); // at the widest too
    CHECK(view.middle == Vec2(71.0f, 19.0f));
    view.zoomBy(1, {80.0f, 85.0f}, 88);
    CHECK(view.zoom == 1);
    CHECK(view.middle == Vec2(80.0f, 85.0f)); // off the grid's edge as it is
    view.zoomBy(-1, {60.0f, 30.0f}, 88);
    CHECK(view.zoom == 0);
    CHECK(view.middle == Vec2(60.0f, 30.0f)); // the widest about the party too
    view.reset(88);
    CHECK_FALSE(view.free);
    CHECK(view.middle == Vec2(44.0f));
}

TEST_CASE("MapView zooms to the party and scrolls by a cell, on the grid") {
    MapView view;
    view.reset(88);
    CHECK(view.zoom == 0);
    CHECK(view.middle == Vec2(44.0f, 44.0f));
    CHECK(view.across(88) == doctest::Approx(88.0f));
    view.scroll({1, 0}, 88); // not at the widest
    CHECK(view.middle == Vec2(44.0f, 44.0f));

    view.zoomBy(1, {25.0f, 50.5f}, 88);
    CHECK(view.zoom == 1);
    CHECK(view.across(88) == doctest::Approx(44.0f));
    CHECK(view.middle == Vec2(25.0f, 50.5f));
    view.scroll({0, -1}, 88);
    CHECK(view.middle == Vec2(25.0f, 49.5f));
    for (int i = 0; i < 40; ++i) {
        view.scroll({-1, 0}, 88);
    }
    CHECK(view.middle.x == doctest::Approx(22.0f)); // half the view from the grid's west edge

    view.zoomBy(5, {3.0f, 87.0f}, 88);
    CHECK(view.zoom == 2);
    CHECK(view.across(88) == doctest::Approx(22.0f));
    CHECK(view.middle == Vec2(11.0f, 77.0f));
    view.zoomBy(-5, {3.0f, 87.0f}, 88);
    CHECK(view.zoom == 0);
    CHECK(view.middle == Vec2(44.0f, 44.0f));
}

TEST_CASE("arrowPixels grows the party's arrow with the map, in whole pixels") {
    CHECK(mm6r::app::arrowPixels(0.75f, 2560.0f / 480.0f) == doctest::Approx(4.0f)); // a full screen of 2560
    CHECK(mm6r::app::arrowPixels(0.75f, 720.0f / 480.0f) == doctest::Approx(1.0f));
    CHECK(mm6r::app::arrowPixels(0.75f, 0.5f) == doctest::Approx(1.0f));
}

TEST_CASE("ringQuads draws a hollow ring around its centre, within the window") {
    const Vec2 centre(50.0f, 50.0f);
    const auto ring = mm6r::app::ringQuads(centre, 10.0f, 2.0f, {0.0f, 0.0f}, {100.0f, 100.0f});
    REQUIRE(ring.size() >= 60); // a square every half of its side round the circle
    for (const auto& quad : ring) {
        const Vec2 middle = quad.position + (quad.size / 2.0f);
        CHECK(quad.size == Vec2(2.0f));
        CHECK(glm::length(middle - centre) == doctest::Approx(10.0f).epsilon(0.001));
    }
    // Cut by the window: only what is wholly inside, none beyond it.
    const auto cut = mm6r::app::ringQuads({0.0f, 50.0f}, 10.0f, 2.0f, {0.0f, 0.0f}, {100.0f, 100.0f});
    CHECK_FALSE(cut.empty());
    CHECK(cut.size() < ring.size());
    for (const auto& quad : cut) {
        CHECK(quad.position.x >= 0.0f);
    }
    CHECK(mm6r::app::ringQuads({500.0f, 500.0f}, 10.0f, 2.0f, {0.0f, 0.0f}, {100.0f, 100.0f}).empty());
    CHECK(mm6r::app::ringQuads(centre, 0.0f, 2.0f, {0.0f, 0.0f}, {100.0f, 100.0f}).empty());
}

TEST_CASE("wrapWords breaks a text between words where a line would be too wide") {
    const auto measure = [](std::string_view text) { return static_cast<float>(text.size()); };
    using Lines = std::vector<std::string>;
    CHECK(mm6r::app::wrapWords("Find the Combination to the vault", 12.0f, measure) ==
          Lines{"Find the", "Combination", "to the vault"});
    CHECK(mm6r::app::wrapWords("  a  b ", 3.0f, measure) == Lines{"a b"});
    CHECK(mm6r::app::wrapWords("", 3.0f, measure).empty());
    CHECK(mm6r::app::wrapWords("abcdef gh", 3.0f, measure) == Lines{"abcdef", "gh"}); // too wide alone
}

TEST_CASE("mapPlaceOf finds the place of the map under a point of the book's window") {
    const mm6r::rules::Exploration rules{.cell = 512.0f, .cells = 88, .full = {}, .partial = {}};
    MapView view;
    view.reset(88);
    CHECK(mm6r::app::mapPlaceOf({0.5f, 0.5f}, view, rules) == Vec2(0.0f, 0.0f));
    CHECK(mm6r::app::mapPlaceOf({0.0f, 0.0f}, view, rules) == Vec2(-44.0f * 512.0f, 44.0f * 512.0f));
    view.zoomBy(1, {25.0f, 66.0f}, 88); // 44 cells across, the middle at 25, 66
    const auto place = mm6r::app::mapPlaceOf({0.5f, 0.5f}, view, rules);
    CHECK(place.x == doctest::Approx((25.0f - 44.0f) * 512.0f));
    CHECK(place.y == doctest::Approx((44.0f - 66.0f) * 512.0f));
}
