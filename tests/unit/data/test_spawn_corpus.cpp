// Corpus test: every monster spawn point of every map of games.lod names one
// of the map's three monsters of MapStats.txt, and every name it makes is a
// monster of dmonlist.bin. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/blv.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/map_stats.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/data/odm.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "support/data_path.h"

using mm6r::data::LodArchive;
using mm6r::data::TabTable;

namespace {

std::string lowered(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

} // namespace

TEST_CASE("data: every monster spawn point names a monster of its map" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath() / "data";
    const auto games = LodArchive::open(dir / "games.lod");
    const auto icons = LodArchive::open(dir / "icons.lod");
    REQUIRE(games.ok());
    REQUIRE(icons.ok());
    const auto statsBytes =
        mm6r::data::unpackDataFile(icons.value().data("mapstats.txt").value(), "mapstats.txt");
    REQUIRE(statsBytes.ok());
    const auto table = TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(statsBytes.value().data()), statsBytes.value().size()),
        "mapstats.txt");
    REQUIRE(table.ok());
    const auto stats = mm6r::data::MapStats::parse(table.value());
    const auto listBytes =
        mm6r::data::unpackDataFile(icons.value().data("dmonlist.bin").value(), "dmonlist.bin");
    REQUIRE(listBytes.ok());
    const auto list = mm6r::data::MonsterList::parse(listBytes.value());
    REQUIRE(list.ok());
    std::vector<std::string> names;
    for (const auto& monster : list.value().entries()) {
        names.push_back(lowered(monster.name));
    }

    int points = 0;
    for (const auto& entry : games.value().entries()) {
        const std::string name = lowered(entry.name);
        const bool outdoor = name.ends_with(".odm");
        if (!outdoor && !name.ends_with(".blv")) {
            continue;
        }
        const auto bytes = mm6r::data::unpackMapEntry(games.value().data(entry), name);
        REQUIRE(bytes.ok());
        std::vector<mm6r::data::BlvSpawn> spawns;
        if (outdoor) {
            spawns = mm6r::data::parseOdm(bytes.value(), name).value().spawns;
        } else {
            spawns = mm6r::data::parseBlv(bytes.value(), name).value().spawns;
        }
        const auto* map = stats.find(name);
        REQUIRE_MESSAGE(map != nullptr, name);
        for (const auto& spawn : spawns) {
            // Monster points: kind 3 indoors, any but 0 outdoors (read from the exe).
            if (outdoor ? spawn.kind == 0 : spawn.kind != 3) {
                continue;
            }
            if (spawn.index < 1 || spawn.index > 12) {
                MESSAGE(name, ": spawn index ", spawn.index);
                continue;
            }
            ++points;
            const auto& monster = map->monsters.at((spawn.index - 1) % 3);
            CHECK_MESSAGE(monster.picture != "0", name, ": index ", spawn.index, " names no monster");
            const int difficulty = std::min(monster.difficulty, 4);
            const std::string letters =
                spawn.index <= 3 ? (difficulty == 0 ? "" : "abc")
                                 : std::string(1, static_cast<char>('a' + ((spawn.index - 4) / 3)));
            for (const char letter : letters.empty() ? std::string(1, '\0') : letters) {
                const std::string kind =
                    lowered(monster.picture) + (letter == '\0' ? "" : std::string(1, letter));
                CHECK_MESSAGE(std::ranges::find(names, kind) != names.end(), name, ": ", kind,
                              " is no monster");
            }
        }
    }
    MESSAGE(points, " monster spawn points");
    CHECK(points > 0);
}
