#include "mm6r/game/outdoor_grid.h"

#include <doctest/doctest.h>

#include <optional>
#include <ostream>
#include <string>

#include "support/terrain_tiles.h"

using mm6r::Vec3;
using mm6r::game::arrivalPosition;
using mm6r::game::GridStep;
using mm6r::game::neighbourMap;
using mm6r::game::overWater;
using mm6r::game::stepOut;

namespace {

constexpr GridStep kNorth{.east = 0, .north = 1};
constexpr GridStep kSouth{.east = 0, .north = -1};
constexpr GridStep kEast{.east = 1, .north = 0};
constexpr GridStep kWest{.east = -1, .north = 0};

} // namespace

TEST_CASE("neighbourMap walks the grid of outdoor maps") {
    CHECK(neighbourMap("oute3.odm", kWest) == std::optional<std::string>("outd3.odm"));
    CHECK(neighbourMap("OutE3.Odm", kNorth) == std::optional<std::string>("oute2.odm"));
    CHECK(neighbourMap("outc2.odm", kEast) == std::optional<std::string>("outd2.odm"));
    CHECK(neighbourMap("outc2.odm", kSouth) == std::optional<std::string>("outc3.odm"));
    CHECK(neighbourMap("outc2.odm", {.east = -1, .north = 1}) == std::optional<std::string>("outb1.odm"));
    CHECK(neighbourMap("oute3.odm", {.east = -1, .north = 1}) == std::optional<std::string>("outd2.odm"));
    CHECK_FALSE(neighbourMap("oute3.odm", kEast).has_value()); // the border of the world
    CHECK_FALSE(neighbourMap("oute3.odm", kSouth).has_value());
    CHECK_FALSE(neighbourMap("oute3.odm", {.east = -1, .north = -1}).has_value());
    CHECK_FALSE(neighbourMap("outa1.odm", kWest).has_value());
    CHECK_FALSE(neighbourMap("outa1.odm", kNorth).has_value());
    CHECK_FALSE(neighbourMap("d01.blv", kNorth).has_value()); // not a grid name
    CHECK_FALSE(neighbourMap("outf1.odm", kWest).has_value());
    CHECK_FALSE(neighbourMap("outa4.odm", kNorth).has_value());
}

TEST_CASE("stepOut finds the edge or corner a position lies past") {
    constexpr float kEdge = 20000.0f;
    CHECK_FALSE(stepOut(Vec3(0.0f), kEdge).has_value());
    CHECK_FALSE(stepOut(Vec3(20000.0f, -20000.0f, 0.0f), kEdge).has_value()); // on the edge is inside
    CHECK(stepOut(Vec3(0.0f, 20001.0f, 0.0f), kEdge) == kNorth);
    CHECK(stepOut(Vec3(0.0f, -20001.0f, 0.0f), kEdge) == kSouth);
    CHECK(stepOut(Vec3(20001.0f, 0.0f, 0.0f), kEdge) == kEast);
    CHECK(stepOut(Vec3(-20001.0f, 0.0f, 0.0f), kEdge) == kWest);
    CHECK(stepOut(Vec3(-20100.0f, 20001.0f, 0.0f), kEdge) == GridStep{.east = -1, .north = 1}); // a corner
}

TEST_CASE("arrivalPosition is as far inside the opposite edge as past this one, read from the exe") {
    const mm6r::rules::Travel travel{.edge = 20000.0f, .wrap = 40000.0f, .days = 5, .dialog = 8};
    const Vec3 west = arrivalPosition({-20001.0f, 1234.0f, 160.0f}, kWest, travel);
    CHECK(west.x == doctest::Approx(19999.0f));
    CHECK(west.y == doctest::Approx(1234.0f));
    CHECK(west.z == doctest::Approx(160.0f));
    const Vec3 north = arrivalPosition({-500.0f, 20300.0f, 0.0f}, kNorth, travel);
    CHECK(north.x == doctest::Approx(-500.0f));
    CHECK(north.y == doctest::Approx(-19700.0f));
    CHECK(arrivalPosition({0.0f, -20001.0f, 0.0f}, kSouth, travel).y == doctest::Approx(19999.0f));
    CHECK(arrivalPosition({20001.0f, 0.0f, 0.0f}, kEast, travel).x == doctest::Approx(-19999.0f));
    const Vec3 corner = arrivalPosition({-20100.0f, 20200.0f, 0.0f}, {.east = -1, .north = 1}, travel);
    CHECK(corner.x == doctest::Approx(19900.0f));
    CHECK(corner.y == doctest::Approx(-19800.0f));
}

TEST_CASE("overWater reads the tile of the cell under a position") {
    const auto tiles = mm6r::test::landAndWaterTiles();
    auto map = mm6r::test::terrainOf(0);
    // Cell (column 3, row 5) is water: x from -32768 + 3 * 512, y from 32768 - 5 * 512 down.
    map.tiles[(5 * mm6r::data::kOdmCells) + 3] = 1;
    CHECK(overWater(map, tiles, {-32768.0f + 1700.0f, 32768.0f - 2700.0f, 0.0f}));
    CHECK_FALSE(overWater(map, tiles, {-32768.0f + 1300.0f, 32768.0f - 2700.0f, 0.0f}));
    CHECK_FALSE(overWater(map, tiles, Vec3(0.0f)));
    CHECK_FALSE(overWater(map, tiles, {40000.0f, 0.0f, 0.0f}));                     // outside the map
    CHECK_FALSE(overWater(mm6r::data::OdmMap{}, tiles, Vec3(0.0f)));                // no terrain
    CHECK(overWater(mm6r::test::terrainOf(1), tiles, {32767.0f, -32767.0f, 0.0f})); // the last cell
}

TEST_CASE("tileSetUnder reads the tile set of the cell under a position") {
    auto tiles = mm6r::test::landAndWaterTiles();
    auto map = mm6r::test::terrainOf(0);
    map.tiles[(5 * mm6r::data::kOdmCells) + 3] = 1; // the water tile, of set 0 as the land
    CHECK(mm6r::game::tileSetUnder(map, tiles, {-32768.0f + 1700.0f, 32768.0f - 2700.0f, 0.0f}) ==
          std::optional<std::uint16_t>(0));
    CHECK_FALSE(mm6r::game::tileSetUnder(map, tiles, {40000.0f, 0.0f, 0.0f}).has_value());
    CHECK_FALSE(mm6r::game::tileSetUnder(mm6r::data::OdmMap{}, tiles, mm6r::Vec3(0.0f)).has_value());
}
