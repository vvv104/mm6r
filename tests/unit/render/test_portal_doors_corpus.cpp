// Corpus test: portals grow with the doors they belong to. Needs
// MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/lod_archive.h"
#include "mm6r/data/map_files.h"
#include "mm6r/game/doors.h"
#include "mm6r/render/portal_visibility.h"

#include <doctest/doctest.h>

#include <numbers>
#include <ostream>

#include "support/data_path.h"

TEST_CASE("render: an open door of Goblinwatch is seen through whatever the pitch" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto games = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "games.lod");
    REQUIRE(games.ok());
    const auto files = mm6r::data::loadIndoorMap(games.value(), "d01");
    REQUIRE(files.ok());
    const auto& map = files.value().geometry;
    // Portal 1443 between sectors 1 and 2 is the 6-unit gap under the door that belongs to it.
    mm6r::game::Doors doors(map, files.value().state);
    const auto door = doors.doorOfFace(1443);
    REQUIRE(door.has_value());
    doors.toggle(door.value_or(0));
    doors.update(100.0f);

    constexpr float kDegree = std::numbers::pi_v<float> / 180.0f;
    for (const float pitch : {-3.0f, 11.0f, 25.0f}) {
        mm6r::render::Camera camera;
        camera.position = {530.0f, 6475.0f, 160.0f}; // in sector 1, looking at the doorway
        camera.yaw = -84.0f * kDegree;
        camera.pitch = pitch * kDegree;
        const auto sector = mm6r::render::findSector(map, camera.position, doors.vertices());
        REQUIRE(sector == std::optional<std::size_t>{1});
        CHECK(mm6r::render::visibleSectors(map, camera, 16.0f / 9.0f, 1, doors.vertices())[2]);
    }
}
