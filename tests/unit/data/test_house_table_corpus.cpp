// Corpus test: 2DEvents.txt and GLOBAL.TXT parse, and every house a map
// script enters is in the table. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/evt.h"
#include "mm6r/data/house_table.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/map_stats.h"
#include "mm6r/data/npc_table.h"
#include "mm6r/data/numbered_text.h"
#include "mm6r/rules/journeys.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <ostream>
#include <set>
#include <string>
#include <string_view>

#include "support/data_path.h"

using mm6r::data::LodArchive;
using mm6r::data::TabTable;

namespace {

TabTable tableOf(const LodArchive& icons, const std::string& name) {
    const auto bytes = mm6r::data::unpackDataFile(icons.data(name).value(), name).value();
    return TabTable::parse(std::string_view(reinterpret_cast<const char*>(bytes.data()), bytes.size()), name)
        .value();
}

} // namespace

TEST_CASE("data: the houses of 2DEvents.txt are those the map scripts enter" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto icons = LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto houses = mm6r::data::HouseTable::parse(tableOf(icons.value(), "2devents.txt"));
    CHECK(houses.houses().size() == 557);
    const auto* store = houses.find(42);
    REQUIRE(store != nullptr);
    CHECK(store->type == "General Store");
    CHECK(store->opens == 5);
    CHECK(store->closes == 22);

    std::size_t entered = 0;
    std::set<std::uint32_t> missing;
    for (const auto& entry : icons.value().entries()) {
        const std::string& name = entry.name;
        if (name.size() < 4 ||
            (name.substr(name.size() - 4) != ".evt" && name.substr(name.size() - 4) != ".EVT")) {
            continue;
        }
        const auto bytes = mm6r::data::unpackDataFile(icons.value().data(entry), name);
        REQUIRE(bytes.ok());
        const auto script = mm6r::data::EvtScript::parse(bytes.value(), name);
        REQUIRE(script.ok());
        for (const auto& step : script.value().steps()) {
            if (step.op != static_cast<std::uint8_t>(mm6r::data::EvtOp::SpeakInHouse) ||
                step.args.size() != 4) {
                continue;
            }
            const auto number = static_cast<std::uint32_t>(step.args[0]) |
                                (static_cast<std::uint32_t>(step.args[1]) << 8U) |
                                (static_cast<std::uint32_t>(step.args[2]) << 16U) |
                                (static_cast<std::uint32_t>(step.args[3]) << 24U);
            ++entered;
            if (houses.find(number) == nullptr) {
                missing.insert(number);
            }
        }
    }
    CHECK(entered > 400);
    // Only the end of the Hive (event 60) enters numbers past the table.
    CHECK(missing == std::set<std::uint32_t>{600, 601});

    // The people of NPCdata.txt live in houses of the table and talk about
    // events of global.evt, each a topic of npctopic.txt.
    const auto npcs = mm6r::data::NpcTable::parse(tableOf(icons.value(), "npcdata.txt"));
    const auto topics = mm6r::data::NumberedText::parse(tableOf(icons.value(), "npctopic.txt"));
    const auto globalBytes =
        mm6r::data::unpackDataFile(icons.value().data("global.evt").value(), "global.evt");
    REQUIRE(globalBytes.ok());
    const auto global = mm6r::data::EvtScript::parse(globalBytes.value(), "global.evt");
    REQUIRE(global.ok());
    CHECK(npcs.npcs().size() == 398);
    std::size_t housed = 0;
    std::size_t talks = 0;
    for (const auto& npc : npcs.npcs()) {
        if (npc.house != 0 && npc.house != mm6r::data::Npc::kNoHouse) {
            ++housed;
            CHECK_MESSAGE(houses.find(npc.house) != nullptr, npc.name, " house ", npc.house);
        }
        for (const auto event : npc.events) {
            if (event != 0) {
                ++talks;
                CHECK_MESSAGE(!topics.at(event).empty(), npc.name, " topic ", event);
                // The topics global.evt lacks are the game's own: teaching a
                // skill to expert or master (200-259), joining a guild
                // (381-397), the bounty hunt (399), the arena's award (400) and
                // "I lost it" (45).
                const bool own = event == 45 || (event >= 200 && event <= 259) ||
                                 (event >= 381 && event <= 397) || event == 399 || event == 400;
                CHECK_MESSAGE((own || !global.value().event(static_cast<std::uint16_t>(event)).empty()),
                              npc.name, " ", event);
            }
        }
    }
    CHECK(housed > 300);
    CHECK(talks > 200);

    const auto text = mm6r::data::NumberedText::parse(tableOf(icons.value(), "global.txt"));
    CHECK(text.at(414).find("%d") != std::string_view::npos); // the opening hours of a closed house
}

TEST_CASE("data: the journeys of rules/mm6.json leave from stables and boats and lead to maps" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto icons = LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto houses = mm6r::data::HouseTable::parse(tableOf(icons.value(), "2devents.txt"));
    const auto maps = mm6r::data::MapStats::parse(tableOf(icons.value(), "mapstats.txt"));
    const auto journeys = mm6r::rules::loadJourneys(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(journeys.ok());
    for (const auto& journey : journeys.value().list) {
        const auto* house = houses.find(journey.house);
        REQUIRE(house != nullptr);
        CHECK_MESSAGE((house->type == "Stables" || house->type == "Boats"), house->name);
        CHECK_MESSAGE(maps.nameOf(journey.map).has_value(), journey.map);
    }
    // Every stable and boat has its journeys but the Enterprise of the lake
    // of Free Haven, which asks where to go.
    std::size_t transports = 0;
    for (const auto& house : houses.houses()) {
        if (house.type == "Stables" || house.type == "Boats") {
            ++transports;
            CHECK_MESSAGE((!journeys.value().from(house.number).empty() || house.number == 68), house.name);
        }
    }
    CHECK(transports == 21);
}

TEST_CASE("data: the houses that lead on to a map: the council, the Oracle and six of Free Haven" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto icons = LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto houses = mm6r::data::HouseTable::parse(tableOf(icons.value(), "2devents.txt"));
    const auto maps = mm6r::data::MapStats::parse(tableOf(icons.value(), "mapstats.txt"));
    std::size_t ways = 0;
    std::set<int> places;
    for (const auto& house : houses.houses()) {
        if (house.exitMap == 0) {
            continue;
        }
        ++ways;
        REQUIRE(static_cast<std::size_t>(house.exitMap) <= maps.maps().size());
        CHECK(house.exitPicture >= 1);
        CHECK(house.exitPicture <= 8);
        if (house.exitQuest < 0) {
            places.insert(-house.exitQuest);
        }
    }
    CHECK(ways == 8);
    CHECK(places == std::set<int>{1, 2, 3, 4, 5, 6});
    CHECK(maps.maps()[static_cast<std::size_t>(houses.find(165)->exitMap) - 1].file == "Oracle.Blv");
    CHECK(maps.maps()[static_cast<std::size_t>(houses.find(170)->exitMap) - 1].file == "Sci-Fi.Blv");
    CHECK(maps.maps()[static_cast<std::size_t>(houses.find(286)->exitMap) - 1].file == "Sewer.Blv");
}
