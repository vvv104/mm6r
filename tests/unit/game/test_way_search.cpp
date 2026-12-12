#include "mm6r/game/way_search.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <optional>

using mm6r::Vec2;
using mm6r::Vec3;
using mm6r::game::WaySearch;

namespace {

constexpr float kCell = 64.0f;

// A floor 2000 about the middle with a wall along x = 0 from y = -500 to
// `wallTo`; one end is open when `wallTo` is less than the floor's.
WaySearch::Step room(float wallTo) {
    return [wallTo](Vec3 from, Vec2 to) -> std::optional<Vec3> {
        constexpr float kSide = 2000.0f;
        if (std::abs(to.x) > kSide || std::abs(to.y) > kSide) {
            return std::nullopt;
        }
        const bool across = (from.x < 0.0f) != (to.x < 0.0f);
        if (across && to.y > -kSide && to.y < wallTo) {
            return std::nullopt;
        }
        return Vec3(to, 0.0f);
    };
}

} // namespace

TEST_CASE("WaySearch: goes round a wall to the other side of it") {
    const Vec3 from(-300.0f, 0.0f, 0.0f);
    const Vec3 to(300.0f, 0.0f, 0.0f);
    WaySearch search(from, to, kCell, 100.0f, 10000);
    const auto step = room(500.0f);
    int pieces = 1;
    while (!search.run(50, step)) {
        ++pieces;
    }
    CHECK(pieces > 1); // in pieces
    REQUIRE(search.reached());
    const auto way = search.way();
    REQUIRE_FALSE(way.empty());
    float farthest = 0.0f;
    float length = 0.0f;
    Vec3 was = from;
    for (const auto& at : way) {
        CHECK(step(was, Vec2(at)).has_value());
        farthest = std::max(farthest, at.y);
        length += glm::length(at - was);
        was = at;
    }
    CHECK(farthest >= 500.0f);
    // The shortest round the end is some 1170; by eight ways a little more.
    CHECK(length < 1450.0f);
    CHECK(glm::length(to - way.back()) <= 1.5f * kCell);
}

TEST_CASE("WaySearch: with no way through ends at the place nearest the goal, not reached") {
    const Vec3 from(-900.0f, 700.0f, 0.0f);
    WaySearch search(from, Vec3(300.0f, 0.0f, 0.0f), kCell, 100.0f, 10000);
    while (!search.run(1000, room(5000.0f))) {
    }
    CHECK_FALSE(search.reached());
    CHECK(search.shut());
    CHECK(search.knows({-1500.0f, -900.0f, 0.0f}));
    CHECK_FALSE(search.knows({700.0f, 0.0f, 0.0f}));
    const auto way = search.way();
    REQUIRE_FALSE(way.empty());
    CHECK(way.back().x < 0.0f);
    CHECK(way.back().x > -kCell);
    CHECK(std::abs(way.back().y) <= kCell);
}

TEST_CASE("WaySearch: one that flies goes up onto a higher floor, one that does not cannot") {
    // The floor is 600 higher from x = 0 on; down it goes either way.
    const auto step = [](Vec3 from, Vec2 to) -> std::optional<Vec3> {
        const float floor = to.x < 0.0f ? 0.0f : 600.0f;
        if (std::abs(to.x) > 1000.0f || std::abs(to.y) > 1000.0f || floor > from.z + 40.0f) {
            return std::nullopt;
        }
        return Vec3(to, floor);
    };
    const auto up = [](Vec3 from, Vec2 to) -> std::optional<Vec3> {
        const bool higher = std::abs(to.x) < 1000.0f && std::abs(to.y) < 1000.0f && to.x >= 0.0f;
        return higher && from.z < 600.0f ? std::optional(Vec3(to, 600.0f)) : std::nullopt;
    };
    const Vec3 from(-500.0f, 0.0f, 0.0f);
    const Vec3 to(500.0f, 0.0f, 600.0f);
    WaySearch walks(from, to, kCell, 100.0f, 10000);
    CHECK(walks.run(10000, step));
    CHECK_FALSE(walks.reached());
    WaySearch flies(from, to, kCell, 100.0f, 10000);
    CHECK(flies.run(10000, step, up));
    CHECK(flies.reached());
}

TEST_CASE("WaySearch: looks at no more places than it may") {
    int asked = 0;
    const auto open = room(-5000.0f);
    WaySearch search({-1900.0f, 0.0f, 0.0f}, {1900.0f, 0.0f, 900.0f}, kCell, 100.0f, 20);
    CHECK(search.run(1000, [&](Vec3 from, Vec2 to) {
        ++asked;
        return open(from, to);
    }));
    CHECK_FALSE(search.reached());
    CHECK(asked <= 20 * 8);
}
