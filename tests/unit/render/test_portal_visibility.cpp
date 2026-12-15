#include "mm6r/render/portal_visibility.h"

#include <doctest/doctest.h>
#include <glm/ext/scalar_constants.hpp>

#include <cstdint>
#include <optional>
#include <ostream>
#include <vector>

using mm6r::Vec3;
using mm6r::data::BlvFace;
using mm6r::data::BlvMap;
using mm6r::render::Camera;
using mm6r::render::findSector;
using mm6r::render::visibleSectors;

namespace {

constexpr std::int32_t kOne = 0x10000;

std::uint16_t addVertex(BlvMap& map, std::int16_t x, std::int16_t y, std::int16_t z) {
    map.vertices.push_back({.x = x, .y = y, .z = z});
    return static_cast<std::uint16_t>(map.vertices.size() - 1);
}

std::uint16_t addFace(BlvMap& map, BlvFace face) {
    map.faces.push_back(std::move(face));
    return static_cast<std::uint16_t>(map.faces.size() - 1);
}

// A floor rectangle at height 0 for sector `sector`.
void addFloor(BlvMap& map, std::uint16_t sector, std::int16_t x0, std::int16_t y0, std::int16_t x1,
              std::int16_t y1) {
    BlvFace floor;
    floor.normal = {0, 0, kOne};
    floor.polygonType = static_cast<std::uint8_t>(mm6r::data::BlvPolygonType::Floor);
    floor.sector = sector;
    floor.vertices = {addVertex(map, x0, y0, 0), addVertex(map, x1, y0, 0), addVertex(map, x1, y1, 0),
                      addVertex(map, x0, y1, 0)};
    const auto id = addFace(map, floor);
    map.sectors[sector].floors.push_back(id);
    map.sectors[sector].bounds = {.minX = x0, .maxX = x1, .minY = y0, .maxY = y1, .minZ = 0, .maxZ = 500};
}

// A rectangular portal between sectors `a` and `b` in the plane x = `x`
// (normal +x) spanning y0..y1, z0..z1.
void addPortalX(BlvMap& map, std::uint16_t a, std::uint16_t b, std::int16_t x, std::int16_t y0,
                std::int16_t y1, std::int16_t z0, std::int16_t z1) {
    BlvFace portal;
    portal.attributes = BlvFace::kPortal;
    portal.normal = {kOne, 0, 0};
    portal.distance = -x * kOne;
    portal.sector = a;
    portal.backSector = static_cast<std::int16_t>(b);
    portal.vertices = {addVertex(map, x, y0, z0), addVertex(map, x, y1, z0), addVertex(map, x, y1, z1),
                       addVertex(map, x, y0, z1)};
    const auto id = addFace(map, portal);
    map.sectors[a].portals.push_back(id);
    map.sectors[b].portals.push_back(id);
}

// Same in the plane y = `y` (normal +y) spanning x0..x1.
void addPortalY(BlvMap& map, std::uint16_t a, std::uint16_t b, std::int16_t y, std::int16_t x0,
                std::int16_t x1, std::int16_t z0, std::int16_t z1) {
    BlvFace portal;
    portal.attributes = BlvFace::kPortal;
    portal.normal = {0, kOne, 0};
    portal.distance = -y * kOne;
    portal.sector = a;
    portal.backSector = static_cast<std::int16_t>(b);
    portal.vertices = {addVertex(map, x0, y, z0), addVertex(map, x1, y, z0), addVertex(map, x1, y, z1),
                       addVertex(map, x0, y, z1)};
    const auto id = addFace(map, portal);
    map.sectors[a].portals.push_back(id);
    map.sectors[b].portals.push_back(id);
}

// Rooms 1, 2, 3 in a row along +x (1000 units each, y 0..1000); room 4 north
// of room 2. Room 1 sees room 2 through a small window at x = 1000; rooms 2
// and 3 share a full wall opening; room 4 opens to room 2 at y = 1000.
BlvMap rooms() {
    BlvMap map;
    map.sectors.resize(5); // sector 0 is unused, as in the original
    addFloor(map, 1, 0, 0, 1000, 1000);
    addFloor(map, 2, 1000, 0, 2000, 1000);
    addFloor(map, 3, 2000, 0, 3000, 1000);
    addFloor(map, 4, 1000, 1000, 2000, 2000);
    addPortalX(map, 1, 2, 1000, 400, 600, 200, 300);
    addPortalX(map, 2, 3, 2000, 0, 1000, 0, 500);
    addPortalY(map, 2, 4, 1000, 1200, 1800, 0, 500);
    return map;
}

Camera cameraAt(Vec3 position, float yaw) {
    Camera camera;
    camera.position = position;
    camera.yaw = yaw;
    return camera;
}

constexpr float kPi = glm::pi<float>();

} // namespace

TEST_CASE("findSector: of floors one over another the nearest at or below the point, never one above") {
    BlvMap map;
    map.sectors.resize(3);
    addFloor(map, 1, 0, 0, 1000, 1000);
    addFloor(map, 2, 0, 0, 1000, 1000);
    // Sector 2's floor raised to 40, over sector 1's at 0.
    map.faces.back().distance = -40 * kOne;
    for (const auto v : map.faces.back().vertices) {
        map.vertices[v].z = 40;
    }
    CHECK(findSector(map, {500.0f, 500.0f, 20.0f}) == std::optional<std::size_t>{1});
    CHECK(findSector(map, {500.0f, 500.0f, 60.0f}) == std::optional<std::size_t>{2});
    // A floor alone is taken though the point be under it (read from the exe).
    BlvMap one;
    one.sectors.resize(2);
    addFloor(one, 1, 0, 0, 1000, 1000);
    CHECK(findSector(one, {500.0f, 500.0f, -20.0f}) == std::optional<std::size_t>{1});
}

TEST_CASE("findSector picks the sector whose floor is under the point") {
    const auto map = rooms();
    CHECK(findSector(map, {500.0f, 500.0f, 160.0f}) == std::optional<std::size_t>{1});
    CHECK(findSector(map, {1500.0f, 1500.0f, 10.0f}) == std::optional<std::size_t>{4});
    CHECK(findSector(map, {2500.0f, 10.0f, -20.0f}) == std::optional<std::size_t>{3}); // within tolerance
    CHECK_FALSE(findSector(map, {500.0f, 500.0f, -500.0f}).has_value());               // below the floor
    CHECK_FALSE(findSector(map, {5000.0f, 500.0f, 100.0f}).has_value());
}

TEST_CASE("visibleSectors follows portals that are on screen") {
    const auto map = rooms();

    // Room 1 looking east through the window: room 2 and room 3 behind it;
    // the opening to room 4 is far outside the window.
    auto seen = visibleSectors(map, cameraAt({500.0f, 500.0f, 250.0f}, 0.0f), 16.0f / 9.0f, 1);
    REQUIRE(seen.size() == 5);
    CHECK_FALSE(seen[0]);
    CHECK(seen[1]);
    CHECK(seen[2]);
    CHECK(seen[3]);
    CHECK_FALSE(seen[4]);

    // Looking west: every portal is behind the camera.
    seen = visibleSectors(map, cameraAt({500.0f, 500.0f, 250.0f}, kPi), 16.0f / 9.0f, 1);
    CHECK(seen[1]);
    CHECK_FALSE(seen[2]);
    CHECK_FALSE(seen[3]);

    // In room 2 looking north-east: room 4 and room 3 through their openings,
    // room 1 behind.
    seen = visibleSectors(map, cameraAt({1500.0f, 300.0f, 250.0f}, kPi / 4.0f), 16.0f / 9.0f, 2);
    CHECK_FALSE(seen[1]);
    CHECK(seen[2]);
    CHECK(seen[3]);
    CHECK(seen[4]);
}

TEST_CASE("visibleSectors takes the vertices where doors have moved them") {
    const auto map = rooms();
    // Looking east and up at 40 degrees, the window (z 200..300) is below the view.
    auto camera = cameraAt({500.0f, 500.0f, 250.0f}, 0.0f);
    camera.pitch = 40.0f * kPi / 180.0f;
    CHECK_FALSE(visibleSectors(map, camera, 16.0f / 9.0f, 1)[2]);
    // A door lifted the top of the window (its vertices 18 and 19) to z 1000: now it is in view.
    std::vector<Vec3> moved;
    for (const auto& v : map.vertices) {
        moved.emplace_back(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
    }
    moved[18].z = 1000.0f;
    moved[19].z = 1000.0f;
    CHECK(visibleSectors(map, camera, 16.0f / 9.0f, 1, moved)[2]);
    CHECK(findSector(map, {500.0f, 500.0f, 160.0f}, moved) == std::optional<std::size_t>{1});
}

TEST_CASE("visibleSectors sees through a portal the camera stands in") {
    const auto map = rooms();
    // Exactly in the plane of the opening between rooms 2 and 3, looking
    // along it: the opening projects to nothing but room 3 is around the camera.
    const auto seen = visibleSectors(map, cameraAt({2000.0f, 500.0f, 250.0f}, kPi / 2.0f), 1.0f, 2);
    CHECK(seen[2]);
    CHECK(seen[3]);
}

TEST_CASE("facesOnScreen flags the faces turned to the camera within what their sector is seen through") {
    auto map = rooms();
    // The east wall of room 3, facing west, and the same wall turned east.
    const auto wall = [&](std::int32_t nx) {
        BlvFace face;
        face.normal = {nx, 0, 0};
        face.distance = -nx * 3000;
        face.polygonType = static_cast<std::uint8_t>(mm6r::data::BlvPolygonType::Wall);
        face.sector = 3;
        face.vertices = {addVertex(map, 3000, 0, 0), addVertex(map, 3000, 1000, 0),
                         addVertex(map, 3000, 1000, 500), addVertex(map, 3000, 0, 500)};
        return addFace(map, face);
    };
    const auto facing = wall(-kOne);
    const auto away = wall(kOne);
    const std::uint16_t floor2 = 1; // rooms(): the floors of rooms 1 to 4 are faces 0 to 3
    const std::uint16_t floor4 = 3;
    const std::uint16_t window = 4; // the portal from room 1 to room 2

    // From room 1 looking east through the window (z 200 to 300): the wall
    // of room 3 shows in it; the floor of room 2 is below what the window
    // shows; room 4 is not seen; a portal is no face to show.
    const auto shown =
        mm6r::render::facesOnScreen(map, cameraAt({500.0f, 500.0f, 250.0f}, 0.0f), 16.0f / 9.0f, 1);
    REQUIRE(shown.size() == map.faces.size());
    CHECK(shown[facing]);
    CHECK_FALSE(shown[away]);
    CHECK_FALSE(shown[floor2]);
    CHECK_FALSE(shown[floor4]);
    CHECK_FALSE(shown[window]);

    // In room 2 looking north-east, low: its floor shows, and room 4's through its opening.
    const auto inside =
        mm6r::render::facesOnScreen(map, cameraAt({1500.0f, 300.0f, 250.0f}, kPi / 4.0f), 16.0f / 9.0f, 2);
    CHECK(inside[floor2]);
    CHECK(inside[floor4]);
}

TEST_CASE("visibleRuns joins the index ranges of flagged sectors") {
    using mm6r::assets::SectorRange;
    using mm6r::render::IndexRun;
    using mm6r::render::visibleRuns;
    const std::vector<SectorRange> ranges{
        {.sector = 1, .firstIndex = 0, .indexCount = 6, .firstLine = 0, .lineCount = 8},
        {.sector = 2, .firstIndex = 6, .indexCount = 3, .firstLine = 8, .lineCount = 6},
        {.sector = 4, .firstIndex = 9, .indexCount = 12, .firstLine = 14, .lineCount = 10},
    };
    CHECK(visibleRuns(ranges, {}, false) == std::vector<IndexRun>{{.first = 0, .count = 21}});
    CHECK(visibleRuns(ranges, {false, true, true, false, false}, false) ==
          std::vector<IndexRun>{{.first = 0, .count = 9}});
    CHECK(visibleRuns(ranges, {false, true, false, false, true}, false) ==
          std::vector<IndexRun>{{.first = 0, .count = 6}, {.first = 9, .count = 12}});
    CHECK(visibleRuns(ranges, {false, true, false, false, true}, true) ==
          std::vector<IndexRun>{{.first = 0, .count = 8}, {.first = 14, .count = 10}});
    CHECK(visibleRuns(ranges, {false, false, true}, false) ==
          std::vector<IndexRun>{{.first = 6, .count = 3}});
    CHECK(visibleRuns({}, {}, false).empty());
}
