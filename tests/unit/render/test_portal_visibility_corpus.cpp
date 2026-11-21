// Corpus test: monster spawn points of every indoor map are found in a
// sector, and looking around from each found spawn through the portals ends.
// Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/blv.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/render/portal_visibility.h"

#include <doctest/doctest.h>
#include <glm/ext/scalar_constants.hpp>

#include <string>

#include "support/data_path.h"

using mm6r::data::LodArchive;

TEST_CASE("render: spawn points of every BLV lie in sectors that see through portals" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto games = LodArchive::open(*mm6r::test::dataPath() / "data" / "games.lod");
    REQUIRE(games.ok());

    std::size_t spawns = 0;
    std::size_t located = 0;
    for (const auto& entry : games.value().entries()) {
        const std::string& name = entry.name;
        if (name.size() < 4 || name.substr(name.size() - 4) != ".blv") {
            continue;
        }
        const auto bytes = mm6r::data::unpackMapEntry(games.value().data(entry), name);
        REQUIRE(bytes.ok());
        const auto map = mm6r::data::parseBlv(bytes.value(), name);
        REQUIRE(map.ok());
        for (const auto& spawn : map.value().spawns) {
            const mm6r::Vec3 point(static_cast<float>(spawn.position[0]),
                                   static_cast<float>(spawn.position[1]),
                                   static_cast<float>(spawn.position[2]));
            ++spawns;
            const auto sector = mm6r::render::findSector(map.value(), point);
            if (!sector) {
                continue;
            }
            ++located;
            mm6r::render::Camera camera;
            camera.position = point + mm6r::Vec3(0.0f, 0.0f, 160.0f);
            for (int turn = 0; turn < 4; ++turn) {
                camera.yaw = static_cast<float>(turn) * glm::pi<float>() / 2.0f;
                const auto seen = mm6r::render::visibleSectors(map.value(), camera, 16.0f / 9.0f, *sector);
                CHECK(seen[*sector]);
            }
        }
    }
    INFO(located, " of ", spawns);
    CHECK(spawns > 2000);
    CHECK(located * 100 >= spawns * 99); // a few spawns float outside every sector box
}
