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
    // A cell of land runs on into the next: no seam between the cells.
    CHECK(grass.vertices[0].uMin > grass.vertices[0].uMax);
    REQUIRE(grass.sectors.size() == 1);
    CHECK(grass.sectors[0].sector == 0);

    const auto& thatch = mesh.batches[1];
    CHECK(thatch.texture == "thatch");
    CHECK_FALSE(thatch.terrain);
    REQUIRE(thatch.vertices.size() == 3);
    CHECK(thatch.vertices[1].x == doctest::Approx(200.0f));
    CHECK(thatch.vertices[1].u == doctest::Approx(0.75f)); // (32 + 16) / 64
    CHECK(thatch.vertices[2].v == doctest::Approx(1.0f));
    // Every corner knows the face's range of the texture, smoothed within it.
    float uMin = 1e9f;
    float uMax = -1e9f;
    float vMax = -1e9f;
    for (const auto& corner : thatch.vertices) {
        uMin = std::min(uMin, corner.u);
        uMax = std::max(uMax, corner.u);
        vMax = std::max(vMax, corner.v);
    }
    for (const auto& corner : thatch.vertices) {
        CHECK(corner.uMin == doctest::Approx(uMin));
        CHECK(corner.uMax == doctest::Approx(uMax));
        CHECK(corner.vMax == doctest::Approx(vMax));
    }

    CHECK(mesh.boundsMax.z == doctest::Approx(400.0f));
    CHECK(mesh.invisibleTriangles.size() == 3); // the trigger, kept apart
}

TEST_CASE("buildOutdoorMesh keeps a cell of land to its tile where the next cell has another") {
    auto map = sampleMap();
    map.models.clear();
    map.tiles[0] = 90;  // tile 1: grass
    map.tiles[1] = 90;  // grass, east of it
    map.tiles[2] = 91;  // tile 2: sand, east of that
    map.tiles[90] = 90; // grass far off, among no other tile
    auto table = mm6r::data::TileTable::parse(mm6r::test::tileTable({"", "grass", "sand"}));
    REQUIRE(table.ok());
    const auto sized = [](std::string_view name) -> std::optional<IVec2> {
        return name == "grass" || name == "sand" ? std::optional<IVec2>(IVec2{128, 128}) : std::nullopt;
    };
    const auto mesh = buildOutdoorMesh(map, table.value(), sized);
    const auto grass =
        std::ranges::find(mesh.batches, std::string("grass"), &mm6r::assets::MeshBatch::texture);
    const auto sand = std::ranges::find(mesh.batches, std::string("sand"), &mm6r::assets::MeshBatch::texture);
    REQUIRE(grass != mesh.batches.end());
    REQUIRE(sand != mesh.batches.end());
    REQUIRE(grass->vertices.size() == 12);
    // The first two cells run on into each other; the second, beside the
    // sand, and the sand keep to their own tiles, so that neither takes the
    // other edge of its own tile at their border; the far one runs on.
    CHECK(grass->vertices[0].uMin > grass->vertices[0].uMax);
    CHECK(grass->vertices[4].uMin == doctest::Approx(0.0f));
    CHECK(grass->vertices[4].uMax == doctest::Approx(1.0f));
    CHECK(grass->vertices[4].vMax == doctest::Approx(1.0f));
    CHECK(sand->vertices[0].uMin == doctest::Approx(0.0f));
    CHECK(sand->vertices[0].uMax == doctest::Approx(1.0f));
    CHECK(grass->vertices[8].uMin > grass->vertices[8].uMax);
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

TEST_CASE("landDistance: how far the water lies from the land") {
    auto map = sampleMap();
    map.models.clear();
    std::ranges::fill(map.tiles, std::uint8_t{91}); // tile 2: water
    map.tiles[(64 * 128) + 64] = 90;                // tile 1: grass, east and south of the middle
    map.tiles[(10 * 128) + 10] = 92;                // tile 3: a shore, not land
    auto table = mm6r::data::TileTable::parse(mm6r::test::tileTableOf({
        {.texture = ""},
        {.texture = "grass"},
        {.texture = "water", .tileSet = 5, .attributes = mm6r::data::TileDesc::kWater},
        {.texture = "shoreN", .tileSet = 5, .attributes = 0x0300},
    }));
    REQUIRE(table.ok());
    constexpr std::size_t kSide = 256; // 2 points a cell, 256 map units apart
    const auto distance = mm6r::assets::landDistance(map, table.value(), kSide, 4096.0f);
    REQUIRE(distance.size() == kSide * kSide);
    const auto at = [&](std::size_t r, std::size_t c) { return distance[(r * kSide) + c]; };
    CHECK(at(128, 128) == doctest::Approx(0.0f));
    CHECK(at(129, 129) == doctest::Approx(0.0f));
    CHECK(at(128, 131) == doctest::Approx(512.0f)); // two points east of the cell
    CHECK(at(128, 126) == doctest::Approx(512.0f));
    CHECK(at(20, 20) > 3000.0f);                 // the shore is not land
    CHECK(at(0, 0) == doctest::Approx(4096.0f)); // as far as it counts

    // A shore whose picture is land in its west half: the line runs down its middle.
    constexpr std::size_t kFine = 2048; // 16 points a cell, 32 map units apart
    std::size_t asked = 0;
    const auto half = [&](std::size_t tile, float x, float y) {
        CHECK(tile == 3);
        CHECK(y >= 0.0f);
        CHECK(y < 1.0f);
        ++asked;
        return x < 0.5f;
    };
    const auto fine = mm6r::assets::landDistance(map, table.value(), kFine, 4096.0f, half);
    const auto near = [&](std::size_t r, std::size_t c) { return fine[(r * kFine) + c]; };
    CHECK(asked == 16 * 16);
    CHECK(near(165, 163) == doctest::Approx(0.0f));  // the west half of the cell (10, 10)
    CHECK(near(165, 168) == doctest::Approx(32.0f)); // the first point of its water
    CHECK(near(165, 175) == doctest::Approx(256.0f));

    // Into the land: from the water.
    const auto inland = mm6r::assets::waterDistance(map, table.value(), kSide, 4096.0f);
    CHECK(inland[(128 * kSide) + 128] == doctest::Approx(256.0f)); // the land cell's edge
    CHECK(inland[(20 * kSide) + 20] == doctest::Approx(0.0f));     // the water

    // A rock standing in the water, 300 units round: land too.
    const std::vector<mm6r::Vec3> rocks{mm6r::Vec3(-20000.0f, 20000.0f, 300.0f)};
    const auto withRock = mm6r::assets::landDistance(map, table.value(), kSide, 4096.0f, {}, rocks);
    CHECK(withRock[(49 * kSide) + 49] == doctest::Approx(0.0f));
    CHECK(withRock[(49 * kSide) + 52] == doctest::Approx(512.0f));
    CHECK(at(49, 49) > 3000.0f); // not without it
    const auto rockInland = mm6r::assets::waterDistance(map, table.value(), kSide, 4096.0f, {}, rocks);
    CHECK(rockInland[(49 * kSide) + 49] > 0.0f);
    CHECK(rockInland[(49 * kSide) + 52] == doctest::Approx(0.0f));
}

TEST_CASE("openWater: a river is narrow, the sea open") {
    // A field 16 points square: land on the left, a river of 2 points, land,
    // then open water on the right.
    constexpr std::size_t kSide = 16;
    std::vector<float> distance(kSide * kSide, 0.0f);
    for (std::size_t r = 0; r < kSide; ++r) {
        distance[(r * kSide) + 3] = 100.0f; // the river
        distance[(r * kSide) + 4] = 100.0f;
        for (std::size_t c = 9; c < kSide; ++c) {
            distance[(r * kSide) + c] = 100.0f * static_cast<float>(c - 8);
        }
    }
    const auto open = mm6r::assets::openWater(distance, kSide, 2);
    REQUIRE(open.size() == distance.size());
    CHECK(open[(5 * kSide) + 3] == doctest::Approx(100.0f));  // the river, the land on both sides
    CHECK(open[(5 * kSide) + 10] == doctest::Approx(400.0f)); // the sea's shore sees farther out
    CHECK(open[(5 * kSide) + 8] == doctest::Approx(200.0f));
    CHECK(mm6r::assets::openWater(distance, kSide + 1, 2).empty());
}

TEST_CASE("riverFlow: a river runs to the sea it falls into; a lake stands") {
    // 16 points square, all land but: a river down the column 4 from the
    // north edge to the row 12, falling into the sea below it (rows 12 on),
    // and a pond at (3, 12).
    constexpr std::size_t kSide = 16;
    std::vector<float> distance(kSide * kSide, 0.0f);
    std::vector<float> open(kSide * kSide, 0.0f);
    for (std::size_t r = 0; r < 12; ++r) {
        distance[(r * kSide) + 4] = 100.0f;
        open[(r * kSide) + 4] = 100.0f;
    }
    for (std::size_t r = 12; r < kSide; ++r) {
        for (std::size_t c = 0; c < kSide; ++c) {
            distance[(r * kSide) + c] = 1000.0f;
            open[(r * kSide) + c] = 3000.0f;
        }
    }
    distance[(3 * kSide) + 12] = 100.0f;
    open[(3 * kSide) + 12] = 100.0f;
    const auto flow = mm6r::assets::riverFlow(distance, open, kSide, 2000.0f);
    REQUIRE(flow.size() == kSide * kSide);
    // Down the rows is south: y below 0.
    CHECK(flow[(5 * kSide) + 4].y == doctest::Approx(-1.0f));
    CHECK(flow[(5 * kSide) + 4].x == doctest::Approx(0.0f).epsilon(0.01));
    CHECK(flow[(0 * kSide) + 4].y < -0.9f);
    CHECK(flow[(3 * kSide) + 12] == mm6r::Vec2(0.0f)); // the pond
    CHECK(flow[(14 * kSide) + 8] == mm6r::Vec2(0.0f)); // the sea
    CHECK(flow[(5 * kSide) + 8] == mm6r::Vec2(0.0f));  // the land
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

TEST_CASE("modelWaterUnder: the height of a model's pool under a point") {
    auto map = sampleMap();
    map.models.clear();
    auto table = mm6r::data::TileTable::parse(mm6r::test::tileTableOf({
        {.texture = ""},
        {.texture = "grass"},
        {.texture = "water", .tileSet = 5, .attributes = mm6r::data::TileDesc::kWater},
    }));
    REQUIRE(table.ok());
    // A square pool 200 across at height 40, and a stone rim face round it.
    mm6r::data::OdmModel pool;
    pool.vertices = {{0, 0, 40}, {200, 0, 40}, {200, 200, 40}, {0, 200, 40}};
    mm6r::data::OdmFace water;
    water.vertices = {0, 1, 2, 3};
    water.normal = {0, 0, 65536};
    water.texture = "Water";
    mm6r::data::OdmFace rim = water;
    rim.texture = "stone";
    pool.faces = {rim, water};
    map.models.push_back(pool);
    const auto under = mm6r::assets::modelWaterUnder(map, table.value(), mm6r::Vec2(100.0f, 50.0f), 60.0f);
    REQUIRE(under.has_value());
    CHECK(*under == doctest::Approx(40.0f));
    CHECK_FALSE(
        mm6r::assets::modelWaterUnder(map, table.value(), mm6r::Vec2(300.0f, 50.0f), 60.0f).has_value());
    CHECK_FALSE(
        mm6r::assets::modelWaterUnder(map, table.value(), mm6r::Vec2(100.0f, 50.0f), 30.0f).has_value());
}
