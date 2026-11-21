// Corpus test: every *.blv of games.lod parses. Needs MM6R_DATA_PATH;
// skipped otherwise.

#include "mm6r/data/blv.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"

#include <doctest/doctest.h>

#include <string>

#include "support/data_path.h"

using mm6r::data::LodArchive;

namespace {

bool endsWith(const std::string& name, const std::string& suffix) {
    if (name.size() < suffix.size()) {
        return false;
    }
    for (std::size_t i = 0; i < suffix.size(); ++i) {
        const char c = name[name.size() - suffix.size() + i];
        const char lower = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        if (lower != suffix[i]) {
            return false;
        }
    }
    return true;
}

} // namespace

TEST_CASE("data: every BLV of games.lod parses" * doctest::skip(!mm6r::test::hasData())) {
    const auto games = LodArchive::open(*mm6r::test::dataPath() / "data" / "games.lod");
    REQUIRE(games.ok());

    int maps = 0;
    for (const auto& entry : games.value().entries()) {
        if (!endsWith(entry.name, ".blv")) {
            continue;
        }
        const auto bytes = mm6r::data::unpackMapEntry(games.value().data(entry), entry.name);
        REQUIRE(bytes.ok());
        const auto map = mm6r::data::parseBlv(bytes.value(), entry.name);
        if (!map) {
            FAIL(map.error().message, " ", map.error().context);
        }
        ++maps;
        for (const auto& sector : map.value().sectors) {
            for (const auto portal : sector.portals) {
                CHECK(map.value().faces[portal].portal());
            }
            CHECK(sector.darkness >= 0);
            CHECK(sector.darkness <= 31);
        }
        for (const auto& light : map.value().lights) {
            CHECK((light.unknown06 == 0 || light.unknown06 == 8));
            CHECK((light.brightness == 31 || light.brightness == -31)); // -31 once, in d10
            CHECK(light.radius > 0);
        }
        if (entry.name == "d01.blv") {
            CHECK(map.value().vertices.size() == 2287);
            CHECK(map.value().faces.size() == 2291);
            CHECK(map.value().faceExtras.size() == 1727);
            CHECK(map.value().sectors.size() == 59);
            CHECK(map.value().decorations.size() == 178);
            CHECK(map.value().lights.size() == 159);
            CHECK(map.value().bspNodes.size() == 1037);
            CHECK(map.value().spawns.size() == 66);
            CHECK(map.value().outlines.size() == 1743);
            CHECK(map.value().faces[0].texture == "T1wl2REb");
            CHECK(map.value().decorations[0].name == "Party Start");
        }
    }
    CHECK(maps == 52);
}
