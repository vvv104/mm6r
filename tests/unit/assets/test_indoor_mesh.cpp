#include "mm6r/assets/indoor_mesh.h"

#include <doctest/doctest.h>

#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

using mm6r::IVec2;
using mm6r::assets::buildIndoorMesh;
using mm6r::data::BlvFace;
using mm6r::data::BlvMap;
using mm6r::data::DlvDoor;
using mm6r::data::DlvMap;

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

const mm6r::assets::MeshBatch* batch(const mm6r::assets::IndoorMesh& mesh, std::string_view texture) {
    for (const auto& b : mesh.batches) {
        if (b.texture == texture) {
            return &b;
        }
    }
    return nullptr;
}

} // namespace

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

    const auto* wall = batch(mesh, "wall");
    REQUIRE(wall != nullptr);
    CHECK(wall->vertices.size() == 3); // the degenerate face adds nothing
    CHECK(wall->indices.size() == 3);

    CHECK(mesh.boundsMax.x == doctest::Approx(512.0f));
    CHECK(mesh.boundsMax.z == doctest::Approx(256.0f));
    CHECK(mesh.boundsMin.z == doctest::Approx(0.0f));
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
