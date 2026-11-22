#include "mm6r/data/route.h"

#include <doctest/doctest.h>

#include <ostream>
#include <string>

using mm6r::data::MapStats;
using mm6r::data::parseRoute;
using mm6r::data::Route;
using mm6r::data::TabTable;

TEST_CASE("parseRoute reads a destination, its area, weekdays and days") {
    const auto route = parseRoute("Castle Ironfist D3,M,W,F,2");
    REQUIRE(route.has_value());
    CHECK(route->destination == "Castle Ironfist");
    CHECK(route->area == "D3");
    CHECK(route->days == 2);
    CHECK(route->runsOn(1));
    CHECK_FALSE(route->runsOn(2));
    CHECK(route->runsOn(3));
    CHECK(route->runsOn(5));
    CHECK_FALSE(route->runsOn(0));
    CHECK_FALSE(route->runsOn(6));
}

TEST_CASE("parseRoute knows each way the notes write weekdays") {
    CHECK(parseRoute("A B1,Tu,Th,Sa,3")->weekdays == ((1U << 2U) | (1U << 4U) | (1U << 6U)));
    CHECK(parseRoute("A B1,T,F,4")->weekdays == ((1U << 2U) | (1U << 5U)));
    CHECK(parseRoute("A B1,S,Su,4")->weekdays == ((1U << 6U) | (1U << 0U)));
    CHECK(parseRoute("Arena, Sun,1")->weekdays == 1U);
}

TEST_CASE("parseRoute takes a route without weekdays to run every day, and one without an area") {
    const auto daily = parseRoute("Hermit's Isle A3,21");
    REQUIRE(daily.has_value());
    CHECK(daily->destination == "Hermit's Isle");
    CHECK(daily->area == "A3");
    CHECK(daily->days == 21);
    CHECK(daily->weekdays == Route::kEveryDay);
    const auto east = parseRoute("Bootleg Bay East,Tu,F,3");
    REQUIRE(east.has_value());
    CHECK(east->destination == "Bootleg Bay East");
    CHECK(east->area.empty());
    const auto arena = parseRoute("Arena, Sun,1");
    REQUIRE(arena.has_value());
    CHECK(arena->destination == "Arena");
}

TEST_CASE("parseRoute rejects notes that are not routes") {
    CHECK_FALSE(parseRoute("").has_value());
    CHECK_FALSE(parseRoute("-").has_value());
    CHECK_FALSE(
        parseRoute("Any outdoor area,\"Where to?\", set to start location,1 (name of map to teleport)")
            .has_value());
    CHECK_FALSE(parseRoute("Castle D3,Xy,2").has_value());
    CHECK_FALSE(parseRoute("Castle D3,M").has_value());
}

TEST_CASE("routes lists the routes of a house's notes") {
    mm6r::data::House house;
    house.notes = {"New Sorpigal E3,M,W,F,2", "", "Arena, Sun,1"};
    const auto list = mm6r::data::routes(house);
    REQUIRE(list.size() == 2);
    CHECK(list[0].destination == "New Sorpigal");
    CHECK(list[1].destination == "Arena");
}

TEST_CASE("routeMap finds the map by its name first, then by the area") {
    const auto stats = MapStats::parse(TabTable::parse("0\tNew Sorpigal Sewer\td99.blv\r\n"
                                                       "1\tMisty Islands\tOutE2.Odm\r\n"
                                                       "2\tBootleg Bay\tOutD2.Odm\r\n"
                                                       "3\tNew Sorpigal\tOutE3.Odm\r\n"
                                                       "4\tThe Arena\tzarena.blv\r\n"
                                                       "5\tFrozen Highlands\tOutC1.Odm\r\n",
                                                       "MapStats.txt")
                                           .value());
    const auto fileOf = [&stats](std::string_view note) {
        const auto* map = mm6r::data::routeMap(parseRoute(note).value(), stats);
        return map == nullptr ? std::string{} : map->file;
    };
    // The note of the boat Zephyr names area E3 for Mist; the name wins.
    CHECK(fileOf("Mist E3,M,W,F,2") == "OutE2.Odm");
    CHECK(fileOf("Bootleg Bay East,Tu,F,3") == "OutD2.Odm");
    CHECK(fileOf("New Sorpigal E3,M,W,F,2") == "OutE3.Odm");
    CHECK(fileOf("arena, Sun,1") == "zarena.blv");
    CHECK(fileOf("White Cap C1,W,Sa,3") == "OutC1.Odm");
    CHECK(fileOf("Island North,W,1").empty());
    CHECK(fileOf("Volcano A1,Su,2").empty());
}
