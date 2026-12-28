#include "mm6r/assets/still_water.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <string>
#include <vector>

using mm6r::assets::markStillWater;
using mm6r::assets::mirrorLevel;
using mm6r::assets::parseStillWater;
using mm6r::assets::poolStone;
using mm6r::assets::stillDrops;
using mm6r::assets::stillPools;

namespace {

// A pool: a water face 0..100 square at z 0, its four sides down from a rim
// at 16 (two of "rim", one of "other", one water too), and a floor apart.
mm6r::data::BlvMap pool() {
    mm6r::data::BlvMap map;
    const auto vertex = [&map](std::int16_t x, std::int16_t y, std::int16_t z) {
        map.vertices.push_back({x, y, z});
        return static_cast<std::uint16_t>(map.vertices.size() - 1);
    };
    const auto a = vertex(0, 0, 0);
    const auto b = vertex(100, 0, 0);
    const auto c = vertex(100, 100, 0);
    const auto d = vertex(0, 100, 0);
    const auto a2 = vertex(0, 0, 16);
    const auto b2 = vertex(100, 0, 16);
    const auto c2 = vertex(100, 100, 16);
    const auto d2 = vertex(0, 100, 16);
    const auto face = [&map](std::string texture, std::vector<std::uint16_t> corners, std::uint16_t sector) {
        mm6r::data::BlvFace f;
        f.texture = std::move(texture);
        f.vertices = std::move(corners);
        f.sector = sector;
        map.faces.push_back(std::move(f));
    };
    face("PoolA", {a, b, c, d}, 2);
    face("Rim", {a, b, b2, a2}, 2);
    face("rim", {b, c, c2, b2}, 2);
    face("Other", {c, d, d2, c2}, 2);
    face("poolb", {d, a, a2, d2}, 2);
    face("Floor", {vertex(200, 0, 0), vertex(300, 0, 0), vertex(300, 100, 0)}, 3);
    return map;
}

} // namespace

TEST_CASE("parseStillWater reads the textures of still water, lower case; none without the list") {
    const auto read = parseStillWater(R"({"still": ["PoolA", "poolb"]})", "water.json");
    REQUIRE(read.ok());
    CHECK(read.value() == std::vector<std::string>{"poola", "poolb"});

    const auto none = parseStillWater("{}", "water.json");
    REQUIRE(none.ok());
    CHECK(none.value().empty());

    CHECK_FALSE(parseStillWater("[]", "water.json").ok());
    CHECK_FALSE(parseStillWater(R"({"still": "poola"})", "water.json").ok());
    const auto bad = parseStillWater(R"({"still": ["poola", 3]})", "water.json");
    REQUIRE_FALSE(bad.ok());
    CHECK(bad.error().context == "water.json: still[1]");
}

TEST_CASE("markStillWater marks the batches of those textures as water, of any case") {
    mm6r::assets::WorldMesh mesh;
    mesh.batches.resize(3);
    mesh.batches[0].texture = "PoolA";
    mesh.batches[1].texture = "wall";
    mesh.batches[2].texture = "poolb";
    const std::vector<std::string> still{"poola", "poolb"};
    markStillWater(mesh, still);
    CHECK(mesh.batches[0].water);
    CHECK_FALSE(mesh.batches[1].water);
    CHECK(mesh.batches[2].water);
    CHECK(mesh.batches[0].bottom.empty());

    const auto map = pool();
    markStillWater(mesh, still, &map);
    CHECK(mesh.batches[0].bottom == "Rim");
    CHECK(mesh.batches[1].bottom.empty());
}

TEST_CASE("poolStone: the texture most of the faces by a pool bear, not water; none without") {
    const auto map = pool();
    const std::vector<std::string> still{"poola", "poolb"};
    CHECK(poolStone(map, "POOLA", still) == "Rim"); // Rim and rim, one name of any case
    CHECK(poolStone(map, "floor", still).empty());  // nothing by it
    CHECK(poolStone(map, "nothing", still).empty());
}

TEST_CASE("stillPools and mirrorLevel: the level of the nearest pool seen below the eye") {
    const auto map = pool();
    const std::vector<std::string> still{"poola"};
    const auto pools = stillPools(map, still);
    REQUIRE(pools.size() == 1);
    CHECK(pools[0].sector == 2);
    CHECK(pools[0].level == doctest::Approx(0.0f));
    CHECK(pools[0].middle.x == doctest::Approx(50.0f));

    std::vector<bool> seen(4, false);
    CHECK_FALSE(mirrorLevel(pools, seen, {50, 50, 100}).has_value()); // its sector not seen
    seen[2] = true;
    REQUIRE(mirrorLevel(pools, seen, {50, 50, 100}).has_value());
    CHECK(*mirrorLevel(pools, seen, {50, 50, 100}) == doctest::Approx(0.0f));
    CHECK_FALSE(mirrorLevel(pools, seen, {50, 50, -10}).has_value()); // the eye under it

    std::vector<mm6r::assets::StillPool> two{{.sector = 2, .level = 0.0f, .middle = {0, 0, 0}},
                                             {.sector = 2, .level = 50.0f, .middle = {1000, 0, 50}}};
    CHECK(*mirrorLevel(two, seen, {900, 0, 200}) == doctest::Approx(50.0f));
}

TEST_CASE("stillDrops: drops within the pools seen, now and then, the nearest first, the same each time") {
    // A long narrow pool, 2000 by 100, and a second far off.
    mm6r::assets::StillPool narrow{.sector = 1,
                                   .level = 0.0f,
                                   .middle = {1000, 50, 0},
                                   .outline = {{0, 0}, {2000, 0}, {2000, 100}, {0, 100}},
                                   .area = 200000.0f};
    mm6r::assets::StillPool far = narrow;
    far.sector = 2;
    for (auto& corner : far.outline) {
        corner.x += 10000.0f;
    }
    far.middle.x += 10000.0f;
    const std::vector<mm6r::assets::StillPool> pools{narrow, far};
    std::vector<bool> seen{false, true, false};
    std::size_t total = 0;
    float least = 1e9f;
    float most = 0.0f;
    for (int second = 0; second < 300; ++second) {
        const auto drops = stillDrops(pools, seen, second + 0.5, {1000, 50, 100}, 16);
        for (const auto& drop : drops) {
            CHECK(drop.age >= 0.0f);
            CHECK(drop.age < mm6r::assets::kDropLife);
            CHECK(drop.place.x >= 0.0f);
            CHECK(drop.place.x <= 2000.0f); // never the far pool, not seen
            CHECK(drop.place.y >= 0.0f);
            CHECK(drop.place.y <= 100.0f);
            least = std::min(least, drop.place.y);
            most = std::max(most, drop.place.y);
        }
        total += drops.size();
    }
    // About one drop in 1.5 seconds, each seen 4.5 seconds: some 900 seen
    // in all; across the whole width of the pool, its middle too.
    CHECK(total > 400);
    CHECK(total < 1600);
    CHECK(least < 20.0f);
    CHECK(most > 80.0f);
    CHECK(stillDrops(pools, seen, 100.25, {}, 16).size() == stillDrops(pools, seen, 100.25, {}, 16).size());
    CHECK(stillDrops(pools, seen, 100.25, {}, 1).size() <= 1);
    seen[1] = false;
    CHECK(stillDrops(pools, seen, 100.25, {}, 16).empty());
}

TEST_CASE("stillDrops: a thing flying low over a pool or by it stirs the water under it") {
    const mm6r::assets::StillPool narrow{.sector = 1,
                                         .level = 0.0f,
                                         .middle = {1000, 50, 0},
                                         .outline = {{0, 0}, {2000, 0}, {2000, 100}, {0, 100}},
                                         .area = 200000.0f};
    const std::vector<mm6r::assets::StillPool> pools{narrow};
    const std::vector<bool> seen{false, true};
    const std::vector<mm6r::assets::TrailMark> wakes{
        {.at = {500, 50, 80}, .born = 9.5, .sector = 1, .size = 20},   // low over it
        {.at = {700, 200, 80}, .born = 9.5, .sector = 1, .size = 20},  // by it, 100 off its edge
        {.at = {900, 50, 600}, .born = 9.5, .sector = 1, .size = 20},  // too high
        {.at = {1100, 600, 80}, .born = 9.5, .sector = 1, .size = 20}, // too far off
        {.at = {1300, 50, 80}, .born = 7.0, .sector = 1, .size = 20}}; // long gone
    // No drops of chance: the pool's rate taken at a moment with none.
    std::vector<mm6r::assets::StillDrop> stirred;
    for (const auto& drop : stillDrops(pools, seen, 10.0, {500, 50, 100}, 32, wakes)) {
        if (drop.stirred) {
            stirred.push_back(drop);
        }
    }
    REQUIRE(stirred.size() == 2);
    CHECK(stirred[0].place.x == doctest::Approx(500.0f)); // the nearest the eye first
    // Older by kWakeLead than the mark: its rings come already spread a little.
    CHECK(stirred[0].age == doctest::Approx(0.5f + mm6r::assets::kWakeLead));
    // Stronger than a drop's rings low over the water, to be seen under a
    // ball flying by.
    CHECK(stirred[0].strength ==
          doctest::Approx(mm6r::assets::kWakeStrength * (1.0f - (80.0f / mm6r::assets::kWakeHeight)))
              .epsilon(0.01));
    CHECK(stirred[0].strength > 1.0f);
    CHECK(stirred[1].place.x == doctest::Approx(700.0f));
    CHECK(stirred[1].place.y == doctest::Approx(200.0f));
}
