#include "mm6r/assets/indoor_mesh.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

using mm6r::IVec2;
using mm6r::assets::animationFrameAt;
using mm6r::assets::buildIndoorMesh;
using mm6r::data::BlvFace;
using mm6r::data::BlvMap;
using mm6r::data::DlvDoor;
using mm6r::data::DlvMap;
using mm6r::data::TextureFrame;
using mm6r::data::TextureFrameTable;

namespace {

BlvFace face(std::vector<std::uint16_t> vertices, std::string texture, std::uint16_t extra = 0) {
    BlvFace f;
    f.extra = extra;
    f.sector = 1;
    f.texture = std::move(texture);
    f.textureU.assign(vertices.size(), 0);
    f.textureV.assign(vertices.size(), 0);
    f.xDisplacements.assign(vertices.size(), 0);
    f.yDisplacements.assign(vertices.size(), 0);
    f.zDisplacements.assign(vertices.size(), 0);
    f.vertices = std::move(vertices);
    return f;
}

// A 512 x 512 floor quad, a wall triangle, a portal and a degenerate face.
BlvMap sampleMap() {
    BlvMap map;
    map.vertices = {{0, 0, 0}, {512, 0, 0}, {512, 512, 0}, {0, 512, 0}, {0, 0, 256}};
    auto floor = face({0, 1, 2, 3}, "floor", 1);
    floor.textureU = {0, 128, 128, 0};
    floor.textureV = {0, 0, 64, 64};
    auto wall = face({0, 1, 4}, "wall");
    auto portal = face({1, 2, 4}, "none");
    portal.attributes = BlvFace::kPortal;
    auto degenerate = face({0, 1}, "wall");
    map.faces = {floor, wall, portal, degenerate};
    map.faceExtras.resize(2);
    map.faceExtras[1].textureDeltaU = 64;
    map.faceExtras[1].textureDeltaV = -32;
    map.sectors.resize(2);
    map.sectors[1].darkness = 19;
    return map;
}

std::optional<IVec2> sizes(std::string_view name) {
    if (name == "floor") {
        return IVec2{128, 64};
    }
    if (name == "wall") {
        return IVec2{64, 64};
    }
    return std::nullopt;
}

const mm6r::assets::MeshBatch* batch(const mm6r::assets::WorldMesh& mesh, std::string_view texture) {
    for (const auto& b : mesh.batches) {
        if (b.texture == texture) {
            return &b;
        }
    }
    return nullptr;
}

} // namespace

TEST_CASE("buildIndoorMesh gives every corner its face's plane and sector, for the lights of the exe") {
    auto map = sampleMap();
    for (auto& f : map.faces) {
        if (f.texture == "wall") {
            f.normal = {0, 65536, 0};
        }
    }
    const auto mesh = buildIndoorMesh(map, nullptr, sizes);
    const auto* wall = batch(mesh, "wall");
    REQUIRE(wall != nullptr);
    for (const auto& v : wall->vertices) {
        CHECK(v.nx == doctest::Approx(0.0f));
        CHECK(v.ny == doctest::Approx(1.0f));
        CHECK(v.nz == doctest::Approx(0.0f));
        CHECK(v.sector == doctest::Approx(2.0f)); // sector 1, counted from 1
    }
}

TEST_CASE("buildIndoorMesh splits faces into textured triangles") {
    const auto mesh = buildIndoorMesh(sampleMap(), nullptr, sizes);
    REQUIRE(mesh.batches.size() == 2);
    CHECK(mesh.batches[0].texture == "floor"); // sorted by name
    CHECK(mesh.batches[1].texture == "wall");

    const auto* floor = batch(mesh, "floor");
    REQUIRE(floor != nullptr);
    REQUIRE(floor->vertices.size() == 4);
    CHECK(floor->indices == std::vector<mm6r::u32>{0, 1, 2, 0, 2, 3});
    CHECK(floor->vertices[2].x == doctest::Approx(512.0f));
    CHECK(floor->vertices[2].y == doctest::Approx(512.0f));
    // (u + 64) / 128, (v - 32) / 64
    CHECK(floor->vertices[0].u == doctest::Approx(0.5f));
    CHECK(floor->vertices[0].v == doctest::Approx(-0.5f));
    CHECK(floor->vertices[2].u == doctest::Approx(1.5f));
    CHECK(floor->vertices[2].v == doctest::Approx(0.5f));
    CHECK(floor->vertices[2].darkness == doctest::Approx(19.0f));

    const auto* wall = batch(mesh, "wall");
    REQUIRE(wall != nullptr);
    CHECK(wall->vertices.size() == 3); // the degenerate face adds nothing
    CHECK(wall->indices.size() == 3);

    CHECK(mesh.boundsMax.x == doctest::Approx(512.0f));
    CHECK(mesh.boundsMax.z == doctest::Approx(256.0f));
    CHECK(mesh.boundsMin.z == doctest::Approx(0.0f));
}

TEST_CASE("buildIndoorMesh outlines faces and groups them by sector") {
    auto map = sampleMap();
    map.sectors.resize(3);
    map.faces[0].sector = 2;                       // floor quad
    map.faces.push_back(face({1, 2, 4}, "floor")); // a triangle in sector 1
    const auto mesh = buildIndoorMesh(map, nullptr, sizes);

    const auto* floor = batch(mesh, "floor");
    REQUIRE(floor != nullptr);
    REQUIRE(floor->sectors.size() == 2);
    // Sector 1 first: the triangle, then sector 2: the quad.
    CHECK(floor->sectors[0].sector == 1);
    CHECK(floor->sectors[0].firstIndex == 0);
    CHECK(floor->sectors[0].indexCount == 3);
    CHECK(floor->sectors[0].firstLine == 0);
    CHECK(floor->sectors[0].lineCount == 6);
    CHECK(floor->sectors[1].sector == 2);
    CHECK(floor->sectors[1].firstIndex == 3);
    CHECK(floor->sectors[1].indexCount == 6);
    CHECK(floor->sectors[1].firstLine == 6);
    CHECK(floor->sectors[1].lineCount == 8);
    CHECK(floor->vertices[0].x == doctest::Approx(512.0f)); // the triangle comes first
    CHECK(floor->lines == std::vector<mm6r::u32>{0, 1, 1, 2, 2, 0, 3, 4, 4, 5, 5, 6, 6, 3});

    // The portal triangle is outlined only.
    REQUIRE(mesh.portalLines.size() == 6);
    CHECK(mesh.portalLines[0].x == doctest::Approx(512.0f));
    CHECK(mesh.portalLines[5].z == doctest::Approx(0.0f));
}

TEST_CASE("buildIndoorMesh skips invisible faces") {
    auto map = sampleMap();
    map.faces[1].attributes = BlvFace::kInvisible;
    const auto mesh = buildIndoorMesh(map, nullptr, sizes);
    REQUIRE(mesh.batches.size() == 1);
    CHECK(mesh.batches[0].texture == "floor");
    REQUIRE(mesh.invisibleTriangles.size() == 3); // the wall triangle, for debugging
    CHECK(mesh.invisibleTriangles[2].z == doctest::Approx(256.0f));
}

TEST_CASE("buildIndoorMesh skips faces whose texture does not exist") {
    auto map = sampleMap();
    map.faces[1].texture = "missing";
    const auto mesh = buildIndoorMesh(map, nullptr, sizes);
    REQUIRE(mesh.batches.size() == 1);
    CHECK(mesh.batches[0].texture == "floor");
}

TEST_CASE("buildIndoorMesh moves the vertices of doors that start open") {
    const auto map = sampleMap();
    DlvMap state;
    DlvDoor door;
    door.state = 2;
    door.direction = {0, 0, 0x10000};
    door.moveLength = 100;
    door.vertices = {4};
    door.xOffsets = {0};
    door.yOffsets = {0};
    door.zOffsets = {256};
    DlvDoor closed = door;
    closed.state = 0;
    closed.vertices = {1};
    state.doors = {door, closed};

    const auto mesh = buildIndoorMesh(map, &state, sizes);
    const auto* wall = batch(mesh, "wall");
    REQUIRE(wall != nullptr);
    CHECK(wall->vertices[2].z == doctest::Approx(356.0f));
    CHECK(wall->vertices[1].x == doctest::Approx(512.0f)); // closed door: unchanged
}

namespace {

struct FrameSpec {
    std::string_view texture;
    std::uint16_t time;
    std::uint16_t flags;
};

// dtft.bin bytes with the given frames.
TextureFrameTable frameTable(const std::vector<FrameSpec>& frames) {
    std::vector<std::byte> bytes(4 + (20 * frames.size()));
    const auto put16 = [&bytes](std::size_t at, std::uint16_t value) {
        bytes[at] = static_cast<std::byte>(value & 0xFF);
        bytes[at + 1] = static_cast<std::byte>(value >> 8);
    };
    put16(0, static_cast<std::uint16_t>(frames.size()));
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const std::size_t at = 4 + (20 * i);
        for (std::size_t c = 0; c < frames[i].texture.size(); ++c) {
            bytes[at + c] = static_cast<std::byte>(frames[i].texture[c]);
        }
        put16(at + 14, frames[i].time);
        put16(at + 18, frames[i].flags);
    }
    auto table = TextureFrameTable::parse(bytes);
    REQUIRE(table.ok());
    return std::move(table).value();
}

} // namespace

TEST_CASE("buildIndoorMesh maps moved faces by their plane, shifted with their door or not") {
    // A wall 512 wide and 256 high; u = x / 4, v = (256 - z) / 4 on a 64 x 64 texture.
    BlvMap map;
    map.vertices = {{0, 0, 0}, {512, 0, 0}, {512, 0, 256}, {0, 0, 256}};
    auto wall = face({0, 1, 2, 3}, "wall");
    wall.textureU = {0, 128, 128, 0};
    wall.textureV = {64, 64, 0, 0};
    map.faces = {wall};
    // A door raised its bottom edge by 128.
    const std::vector<mm6r::Vec3> raised{
        {0.0f, 0.0f, 128.0f}, {512.0f, 0.0f, 128.0f}, {512.0f, 0.0f, 256.0f}, {0.0f, 0.0f, 256.0f}};

    // Stored coordinates would stretch the texture over the shorter face.
    const auto stretched = buildIndoorMesh(map, raised, sizes);
    REQUIRE(batch(stretched, "wall") != nullptr);
    CHECK(batch(stretched, "wall")->vertices[0].v == doctest::Approx(1.0f));

    // By the plane, the texture stays where it was: the raised edge shows the middle of it.
    const std::vector<mm6r::assets::TextureShift> fixed{{.face = 0, .shift = mm6r::Vec3(0.0f)}};
    const auto still = buildIndoorMesh(map, raised, sizes, nullptr, fixed);
    CHECK(batch(still, "wall")->vertices[0].v == doctest::Approx(0.5f));
    CHECK(batch(still, "wall")->vertices[1].u == doctest::Approx(2.0f));
    CHECK(batch(still, "wall")->vertices[2].v == doctest::Approx(0.0f));

    // Shifted with the door, the texture rises with the edge: its bottom stays at the edge, and
    // the top edge, where the face ends, shows the middle of it.
    const std::vector<mm6r::assets::TextureShift> moving{{.face = 0, .shift = {0.0f, 0.0f, 128.0f}}};
    const auto carried = buildIndoorMesh(map, raised, sizes, nullptr, moving);
    CHECK(batch(carried, "wall")->vertices[0].v == doctest::Approx(1.0f));
    CHECK(batch(carried, "wall")->vertices[3].v == doctest::Approx(0.5f));
}

TEST_CASE("moveIndoorFaces moves only the given faces, as a full rebuild would") {
    auto map = sampleMap();
    const auto start = mm6r::data::startingVertexPositions(map, nullptr);
    auto mesh = buildIndoorMesh(map, start, sizes);
    REQUIRE(mesh.faces.size() == map.faces.size());
    CHECK(mesh.faces[2].batch == mm6r::assets::FaceVertices::kNotDrawn); // the portal
    CHECK(mesh.faces[3].batch == mm6r::assets::FaceVertices::kNotDrawn); // degenerate

    // Vertex 4 (the top of the wall, face 1) rises by 100.
    auto moved = start;
    moved[4].z += 100.0f;
    const std::vector<mm6r::assets::TextureShift> planar{{.face = 1, .shift = mm6r::Vec3(0.0f)}};
    const std::vector<std::size_t> faces{1};
    const auto changed = mm6r::assets::moveIndoorFaces(mesh, map, moved, faces, planar, sizes);
    const auto rebuilt = buildIndoorMesh(map, moved, sizes, nullptr, planar);
    REQUIRE(changed.size() == 1);
    CHECK(mesh.batches[changed[0]].texture == "wall");
    REQUIRE(mesh.batches.size() == rebuilt.batches.size());
    for (std::size_t b = 0; b < mesh.batches.size(); ++b) {
        REQUIRE(mesh.batches[b].vertices.size() == rebuilt.batches[b].vertices.size());
        for (std::size_t i = 0; i < mesh.batches[b].vertices.size(); ++i) {
            CHECK(mesh.batches[b].vertices[i].z == doctest::Approx(rebuilt.batches[b].vertices[i].z));
            CHECK(mesh.batches[b].vertices[i].u == doctest::Approx(rebuilt.batches[b].vertices[i].u));
            CHECK(mesh.batches[b].vertices[i].v == doctest::Approx(rebuilt.batches[b].vertices[i].v));
        }
    }
}

TEST_CASE("buildIndoorMesh gives animated textures their frames") {
    constexpr std::uint16_t kFirst = TextureFrame::kFirst;
    constexpr std::uint16_t kMore = TextureFrame::kHasMore;
    // "wall" animates through wall, a missing texture and floor; "floor" only
    // appears inside that animation, so the floor batch stays still.
    const auto frames = frameTable({{.texture = "wall", .time = 4, .flags = kFirst | kMore},
                                    {.texture = "gone", .time = 4, .flags = kMore},
                                    {.texture = "floor", .time = 8, .flags = 0}});
    const auto mesh = buildIndoorMesh(sampleMap(), nullptr, sizes, &frames);

    const auto* wall = batch(mesh, "wall");
    REQUIRE(wall != nullptr);
    REQUIRE(wall->animation.size() == 2);
    CHECK(wall->animation[0].texture == "wall");
    CHECK(wall->animation[1].texture == "floor");
    const auto* floor = batch(mesh, "floor");
    REQUIRE(floor != nullptr);
    CHECK(floor->animation.empty());

    // 16 time units per second: wall for 4 units, floor for 8, then again.
    CHECK(animationFrameAt(wall->animation, 0.0) == 0);
    CHECK(animationFrameAt(wall->animation, 0.2) == 0);
    CHECK(animationFrameAt(wall->animation, 0.25) == 1);
    CHECK(animationFrameAt(wall->animation, 0.7) == 1);
    CHECK(animationFrameAt(wall->animation, 0.75) == 0);
    CHECK(animationFrameAt(floor->animation, 0.5) == 0);

    CHECK(buildIndoorMesh(sampleMap(), nullptr, sizes, nullptr).batches[1].animation.empty());
}

namespace {

// A floor 200 x 100 and, along its north edge, two floors 100 x 100 side by
// side: their shared corner (100, 100) lies in the middle of the first's
// edge, a T-junction. A wall far off has a vertex just as near that edge's
// line but runs across it, not along it.
BlvMap junctionMap() {
    BlvMap map;
    map.vertices = {{0, 0, 0},   {200, 0, 0},   {200, 100, 0}, {0, 100, 0},     {100, 100, 0},  {100, 200, 0},
                    {0, 200, 0}, {200, 200, 0}, {150, 101, 0}, {150, 101, 300}, {160, 300, 300}};
    map.faces = {face({0, 1, 2, 3}, "floor"), face({3, 4, 5, 6}, "floor"), face({4, 2, 7, 5}, "floor"),
                 face({8, 9, 10}, "wall")};
    map.sectors.resize(2);
    return map;
}

std::vector<mm6r::Vec3> positionsOf(const BlvMap& map) {
    std::vector<mm6r::Vec3> positions;
    for (const auto& v : map.vertices) {
        positions.emplace_back(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
    }
    return positions;
}

} // namespace

TEST_CASE("edgePoints finds the corner of other faces lying on an edge, where they run along it") {
    const auto map = junctionMap();
    const auto points = mm6r::assets::edgePoints(map, positionsOf(map), nullptr);
    REQUIRE(points.size() == map.faces.size());
    REQUIRE(points[0].size() == 1);
    CHECK(points[0][0].after == 2); // the edge from (200, 100) to (0, 100)
    CHECK(points[0][0].vertex == 4);
    CHECK(points[0][0].along == doctest::Approx(0.5f));
    CHECK(points[1].empty());
    CHECK(points[2].empty());
    // A door's vertex is left out: it moves.
    DlvMap doors;
    doors.doors.resize(1);
    doors.doors[0].vertices = {4};
    CHECK(mm6r::assets::edgePoints(map, positionsOf(map), &doors)[0].empty());
}

TEST_CASE("buildIndoorMesh draws an edge point as a corner, the face a fan about its middle") {
    const auto map = junctionMap();
    const auto mesh = buildIndoorMesh(map, nullptr, sizes);
    const auto& placed = mesh.faces[0];
    REQUIRE(placed.count == 6); // four corners, the edge point, the middle
    const auto* floor = batch(mesh, "floor");
    REQUIRE(floor != nullptr);
    const auto at = [&](std::uint32_t i) {
        const auto& v = floor->vertices[i];
        return mm6r::Vec3(v.x, v.y, v.z);
    };
    CHECK(at(placed.first + 3) == mm6r::Vec3(100.0f, 100.0f, 0.0f));
    CHECK(at(placed.first + 5) == mm6r::Vec3(100.0f, 50.0f, 0.0f));
    // The piece from (200, 100) to (100, 100) is an edge of a triangle.
    bool edge = false;
    for (std::size_t t = 0; t + 2 < floor->indices.size(); t += 3) {
        int ends = 0;
        for (std::size_t k = 0; k < 3; ++k) {
            const auto p = at(floor->indices[t + k]);
            ends += (p == mm6r::Vec3(200.0f, 100.0f, 0.0f) || p == mm6r::Vec3(100.0f, 100.0f, 0.0f)) ? 1 : 0;
        }
        edge = edge || ends == 2;
    }
    CHECK(edge);
}

TEST_CASE("buildIndoorMesh takes edge points found before, as it would find them") {
    const auto map = junctionMap();
    const auto positions = positionsOf(map);
    const auto found = mm6r::assets::edgePoints(map, positions, nullptr);
    const auto fresh = buildIndoorMesh(map, positions, sizes);
    const auto again = buildIndoorMesh(map, positions, sizes, nullptr, {}, nullptr, &found);
    CHECK(again.faces.size() == fresh.faces.size());
    CHECK(again.faces[0].count == fresh.faces[0].count);
    REQUIRE(again.edgePoints.size() == found.size());
    CHECK(again.edgePoints[0].size() == 1);
    // Points of another map's size are found anew.
    const std::vector<std::vector<mm6r::assets::EdgePoint>> wrong(1);
    CHECK(buildIndoorMesh(map, positions, sizes, nullptr, {}, nullptr, &wrong).faces[0].count == 6);
}
