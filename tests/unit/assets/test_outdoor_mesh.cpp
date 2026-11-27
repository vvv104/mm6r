#include "mm6r/assets/outdoor_mesh.h"

#include <doctest/doctest.h>

#include <cmath>
#include <numbers>
#include <optional>
#include <ostream>
#include <span>
#include <string_view>
#include <vector>

#include "support/object_tables.h"

using mm6r::IVec2;
using mm6r::assets::buildOutdoorMesh;
using mm6r::data::OdmMap;

namespace {

// One grass cell in the north-west corner, raised at its north-west corner;
// one model with a roof.
OdmMap sampleMap() {
    OdmMap map;
    map.tileGroups = {{{0, 1}, {5, 2}, {3, 2}, {22, 2}}};
    map.heights.assign(std::size_t{128} * 128, 0);
    map.tiles.assign(std::size_t{128} * 128, 0); // tile 0 has no texture
    map.attributes.assign(std::size_t{128} * 128, 0);
    map.heights[0] = 3;
    map.tiles[0] = 90; // first of group 0: tile 1

    mm6r::data::OdmModel hut;
    hut.vertices = {{0, 0, 400}, {200, 0, 400}, {200, 200, 400}};
    mm6r::data::OdmFace roof;
    roof.vertices = {0, 1, 2};
    roof.textureU = {0, 32, 32};
    roof.textureV = {0, 0, 64};
    roof.textureDeltaU = 16;
    roof.texture = "thatch";
    mm6r::data::OdmFace hidden = roof;
    hidden.texture = "missing";
    mm6r::data::OdmFace trigger = roof;
    trigger.texture = "grass";
    trigger.attributes = mm6r::data::OdmFace::kInvisible;
    hut.faces = {roof, hidden, trigger};
    map.models = {hut};
    return map;
}

mm6r::data::TileTable tiles() {
    auto table = mm6r::data::TileTable::parse(mm6r::test::tileTable({"", "grass"}));
    REQUIRE(table.ok());
    return std::move(table).value();
}

std::optional<IVec2> sizes(std::string_view name) {
    if (name == "grass") {
        return IVec2{128, 128};
    }
    if (name == "thatch") {
        return IVec2{64, 64};
    }
    if (name == "water" || name == "shoreN") {
        return IVec2{128, 128};
    }
    return std::nullopt;
}

} // namespace

TEST_CASE("waterTexture is the first water tile of the map's tile sets") {
    auto map = sampleMap();
    auto table = mm6r::data::TileTable::parse(mm6r::test::tileTableOf({
        {.texture = ""},
        {.texture = "lava", .tileSet = 9, .attributes = mm6r::data::TileDesc::kWater}, // not of the map
        {.texture = "water", .tileSet = 5, .attributes = mm6r::data::TileDesc::kWater},
        {.texture = "water2", .tileSet = 5, .attributes = mm6r::data::TileDesc::kWater},
    }));
    REQUIRE(table.ok());
    CHECK(mm6r::assets::waterTexture(map, table.value()) == "water");
    map.tileGroups = {{{1, 1}, {1, 1}, {1, 1}, {1, 1}}};
    CHECK(mm6r::assets::waterTexture(map, table.value()).empty());
}

TEST_CASE("terrainCorner places the grid around the map centre") {
    const auto map = sampleMap();
    const auto nw = mm6r::assets::terrainCorner(map, 0, 0);
    CHECK(nw.x == doctest::Approx(-32768.0f));
    CHECK(nw.y == doctest::Approx(32768.0f));
    CHECK(nw.z == doctest::Approx(96.0f)); // 3 x 32
    const auto centre = mm6r::assets::terrainCorner(map, 64, 64);
    CHECK(centre.x == doctest::Approx(0.0f));
    CHECK(centre.y == doctest::Approx(0.0f));
}

TEST_CASE("buildOutdoorMesh makes a textured quad per cell and the model faces") {
    const auto mesh = buildOutdoorMesh(sampleMap(), tiles(), sizes);
    REQUIRE(mesh.batches.size() == 2);
    const auto& grass = mesh.batches[0];
    CHECK(grass.texture == "grass");
    REQUIRE(grass.vertices.size() == 4);
    CHECK(grass.indices.size() == 6);
    // North-west, north-east, south-east, south-west.
    CHECK(grass.vertices[0].z == doctest::Approx(96.0f));
    CHECK(grass.vertices[1].x == doctest::Approx(-32256.0f));
    CHECK(grass.vertices[2].y == doctest::Approx(32256.0f));
    CHECK(grass.vertices[1].u == doctest::Approx(1.0f));
    CHECK(grass.vertices[1].v == doctest::Approx(0.0f));
    CHECK(grass.vertices[3].u == doctest::Approx(0.0f));
    CHECK(grass.vertices[3].v == doctest::Approx(1.0f));
    CHECK(grass.vertices[0].darkness == doctest::Approx(0.0f));
    CHECK(grass.terrain);
    REQUIRE(grass.sectors.size() == 1);
    CHECK(grass.sectors[0].sector == 0);

    const auto& thatch = mesh.batches[1];
    CHECK(thatch.texture == "thatch");
    CHECK_FALSE(thatch.terrain);
    REQUIRE(thatch.vertices.size() == 3);
    CHECK(thatch.vertices[1].x == doctest::Approx(200.0f));
    CHECK(thatch.vertices[1].u == doctest::Approx(0.75f)); // (32 + 16) / 64
    CHECK(thatch.vertices[2].v == doctest::Approx(1.0f));

    CHECK(mesh.boundsMax.z == doctest::Approx(400.0f));
    CHECK(mesh.invisibleTriangles.size() == 3); // the trigger, kept apart
}

TEST_CASE("buildOutdoorMesh places maps side by side and cuts each to what it keeps") {
    auto west = sampleMap();
    west.tiles[126] = 90; // a grass cell in the north-east corner too: x 31744..32256
    auto east = sampleMap();
    const std::vector<mm6r::assets::PlacedMap> maps{
        // The west map without its band beyond x 22528, where the east map is.
        {.map = &west, .keepMax = {22528.0f, 1.0e9f}},
        {.map = &east, .offset = {45056.0f, 0.0f}, .keepMin = {-22528.0f, -1.0e9f}},
    };
    const auto mesh = buildOutdoorMesh(maps, tiles(), sizes);
    REQUIRE(mesh.batches.size() == 2);
    const auto& grass = mesh.batches[0];
    CHECK(grass.texture == "grass");
    // The west map's north-west cell; its north-east one is cut; the east
    // map's north-west cell is beyond its kept part (x -32768 < -22528).
    REQUIRE(grass.vertices.size() == 4);
    CHECK(grass.vertices[0].x == doctest::Approx(-32768.0f));
    // Both huts, the east one moved.
    const auto& thatch = mesh.batches[1];
    REQUIRE(thatch.vertices.size() == 6);
    CHECK(thatch.vertices[3].x == doctest::Approx(45056.0f));
    CHECK(thatch.vertices[4].x == doctest::Approx(45256.0f));
    CHECK(thatch.vertices[4].y == doctest::Approx(0.0f));

    // A neighbour of terrain only.
    std::vector<mm6r::assets::PlacedMap> bare = maps;
    bare[1].models = false;
    const auto terrain = buildOutdoorMesh(bare, tiles(), sizes);
    REQUIRE(terrain.batches.size() == 2);
    CHECK(terrain.batches[1].vertices.size() == 3); // the west hut only
}

TEST_CASE("joinedMaps places the neighbours around, a band of each beyond the crossing lines") {
    const OdmMap current;
    const OdmMap east;
    const OdmMap north;
    const OdmMap northEast;
    const std::vector<mm6r::assets::Neighbour> neighbours{
        {.step = {1, 0}, .map = &east}, {.step = {0, 1}, .map = &north}, {.step = {1, 1}, .map = &northEast}};
    const auto maps = mm6r::assets::joinedMaps(current, neighbours, 22528.0f, 45056.0f, 8192.0f);
    REQUIRE(maps.size() == 4);
    // The current map: with its buildings, cut on the east and the north, as
    // it is on the west and the south (no neighbours there).
    CHECK(maps[0].map == &current);
    CHECK(maps[0].models);
    CHECK(maps[0].offset == mm6r::Vec2(0.0f));
    CHECK(maps[0].keepMax.x == doctest::Approx(22528.0f));
    CHECK(maps[0].keepMax.y == doctest::Approx(22528.0f));
    CHECK(maps[0].keepMin.x < -1.0e8f);
    CHECK(maps[0].keepMin.y < -1.0e8f);
    // The east one: terrain only, a band 8192 deep from its west crossing
    // line, along the map and as high as the north band.
    CHECK(maps[1].map == &east);
    CHECK_FALSE(maps[1].models);
    CHECK(maps[1].offset == mm6r::Vec2(45056.0f, 0.0f));
    CHECK(maps[1].keepMin.x == doctest::Approx(-22528.0f));
    CHECK(maps[1].keepMax.x == doctest::Approx(-22528.0f + 8192.0f));
    CHECK(maps[1].keepMax.y == doctest::Approx(22528.0f));
    CHECK(maps[1].keepMin.y < -1.0e8f);
    // The north-east one: a corner 8192 square.
    CHECK(maps[3].offset == mm6r::Vec2(45056.0f, 45056.0f));
    CHECK(maps[3].keepMin.x == doctest::Approx(-22528.0f));
    CHECK(maps[3].keepMax.x == doctest::Approx(-22528.0f + 8192.0f));
    CHECK(maps[3].keepMin.y == doctest::Approx(-22528.0f));
    CHECK(maps[3].keepMax.y == doctest::Approx(-22528.0f + 8192.0f));
}

TEST_CASE("buildOutdoorMesh bends a neighbour's terrain to meet the map beside it") {
    // The map flat at 0, its east neighbour flat at 10 (320 units); grass
    // everywhere.
    OdmMap current = sampleMap();
    current.models.clear();
    current.heights.assign(std::size_t{128} * 128, 0);
    current.tiles.assign(std::size_t{128} * 128, 90);
    OdmMap east = current;
    east.heights.assign(std::size_t{128} * 128, 10);
    const std::vector<mm6r::assets::Neighbour> neighbours{{.step = {1, 0}, .map = &east}};
    auto maps = mm6r::assets::joinedMaps(current, neighbours, 22528.0f, 45056.0f);
    REQUIRE(maps.size() == 2);
    CHECK(maps[1].fitTo == &current);
    maps.erase(maps.begin()); // the neighbour alone
    const auto mesh = buildOutdoorMesh(maps, tiles(), sizes);
    REQUIRE(mesh.batches.size() == 1);
    const auto heightAt = [&mesh](float x) {
        for (const auto& v : mesh.batches[0].vertices) {
            if (std::abs(v.x - x) < 1.0f) {
                return v.z;
            }
        }
        return -1.0f;
    };
    CHECK(heightAt(22528.0f) == doctest::Approx(0.0f));                   // on the edge: the map's
    CHECK(heightAt(22528.0f + (4 * 512.0f)) == doctest::Approx(160.0f));  // halfway
    CHECK(heightAt(22528.0f + (8 * 512.0f)) == doctest::Approx(320.0f));  // its own
    CHECK(heightAt(22528.0f + (12 * 512.0f)) == doctest::Approx(320.0f)); // within the band
}

TEST_CASE("keeps tells what part of a placed map is kept") {
    const mm6r::assets::PlacedMap placed{.keepMin = {-22528.0f, -1.0e9f}, .keepMax = {22528.0f, 22528.0f}};
    CHECK(mm6r::assets::keeps(placed, {0.0f, 0.0f}));
    CHECK(mm6r::assets::keeps(placed, {22528.0f, 22528.0f}));
    CHECK_FALSE(mm6r::assets::keeps(placed, {22600.0f, 0.0f}));
    CHECK_FALSE(mm6r::assets::keeps(placed, {0.0f, 30000.0f}));
    CHECK(mm6r::assets::keeps(placed, {0.0f, -30000.0f}));
}

TEST_CASE("buildOutdoorMesh puts water under shores and draws it first") {
    auto map = sampleMap();
    map.models.clear();
    map.tiles[0] = 91; // tile 2: water
    map.tiles[1] = 92; // tile 3: shore over the water of set 5
    auto table = mm6r::data::TileTable::parse(mm6r::test::tileTableOf({
        {.texture = ""},
        {.texture = "grass"},
        {.texture = "water", .tileSet = 5, .attributes = mm6r::data::TileDesc::kWater},
        {.texture = "shoreN", .tileSet = 5, .attributes = 0x0300},
    }));
    REQUIRE(table.ok());
    const auto mesh = buildOutdoorMesh(map, table.value(), sizes);
    REQUIRE(mesh.batches.size() == 2);
    const auto& water = mesh.batches[0];
    CHECK(water.texture == "water");
    CHECK(water.layer == mm6r::assets::MeshBatch::kUnderLayer);
    CHECK_FALSE(water.colorKey);
    CHECK(water.water);
    CHECK(water.vertices.size() == 8); // the water cell and under the shore
    const auto& shore = mesh.batches[1];
    CHECK(shore.texture == "shoreN");
    CHECK(shore.layer == mm6r::assets::MeshBatch::kMainLayer);
    CHECK(shore.colorKey);
    CHECK_FALSE(shore.water);
    CHECK(shore.vertices.size() == 4);
    CHECK(shore.vertices[0].x == doctest::Approx(water.vertices[4].x));
}
