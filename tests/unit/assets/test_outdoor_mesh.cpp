#include "mm6r/assets/outdoor_mesh.h"

#include <doctest/doctest.h>

#include <algorithm>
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
    map.heights.assign(128 * 128, 0);
    map.tiles.assign(128 * 128, 0); // tile 0 has no texture
    map.attributes.assign(128 * 128, 0);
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

TEST_CASE("buildOutdoorMesh makes water of the faces of wells and fountains") {
    // A model's face of a water tile's texture is water as the sea is.
    auto map = sampleMap();
    map.models.front().faces.front().texture = "water";
    auto table = mm6r::data::TileTable::parse(mm6r::test::tileTableOf({
        {.texture = ""},
        {.texture = "grass"},
        {.texture = "water", .tileSet = 5, .attributes = mm6r::data::TileDesc::kWater},
    }));
    REQUIRE(table.ok());
    const auto mesh = buildOutdoorMesh(map, table.value(), sizes);
    const auto pool = std::ranges::find_if(mesh.batches, [](const auto& batch) { return !batch.terrain; });
    REQUIRE(pool != mesh.batches.end());
    CHECK(pool->water);
    CHECK(pool->layer == mm6r::assets::MeshBatch::kMainLayer);
}

TEST_CASE("buildOutdoorMesh gives the terrain the normals of its slopes and the faces their planes'") {
    auto map = sampleMap();
    // A slope rising to the east round corner (10, 10).
    map.heights[(10 * 128) + 11] = 16;
    const auto up = mm6r::assets::terrainNormal(map, 5, 5);
    CHECK(up.z == doctest::Approx(1.0f));
    const auto slope = mm6r::assets::terrainNormal(map, 10, 10);
    CHECK(slope.x < -0.1f); // turned to the west, away from the rise
    CHECK(slope.y == doctest::Approx(0.0f));
    CHECK(slope.z > 0.5f);
    // The raised north-west corner (0, 0) leans its neighbour (0, 1) to the east.
    CHECK(mm6r::assets::terrainNormal(map, 0, 1).x > 0.0f);

    map.models[0].faces[0].normal = {0, 0, 65536};
    const auto mesh = buildOutdoorMesh(map, tiles(), sizes);
    REQUIRE(mesh.batches.size() == 2);
    const auto& grass = mesh.batches[0];
    CHECK(grass.vertices[1].nx > 0.0f); // the corner (0, 1)
    CHECK(mesh.batches[1].vertices[0].nz == doctest::Approx(1.0f));
}
