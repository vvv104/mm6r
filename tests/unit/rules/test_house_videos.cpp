#include "mm6r/data/house_table.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/data/vid_archive.h"
#include "mm6r/rules/house_videos.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <ostream>
#include <string_view>
#include <utility>
#include <vector>

#include "support/data_path.h"

using mm6r::rules::loadHouseVideos;
using mm6r::rules::parseHouseVideos;

TEST_CASE("parseHouseVideos numbers the videos from 1") {
    const auto videos = parseHouseVideos(R"({"houseVideos": ["first", "second"]})", "test.json");
    REQUIRE(videos.ok());
    CHECK(videos.value().of(1) == "first");
    CHECK(videos.value().of(2) == "second");
    CHECK(videos.value().of(0).empty());
    CHECK(videos.value().of(3).empty());
    CHECK(parseHouseVideos(R"({"travel": {}})", "test.json").value().names.empty());
}

TEST_CASE("parseHouseVideos names what is wrong") {
    CHECK(parseHouseVideos("{", "a.json").error().context == "a.json");
    CHECK(parseHouseVideos(R"({"houseVideos": {}})", "b.json").error().context == "b.json: houseVideos");
    CHECK(parseHouseVideos(R"({"houseVideos": ["a", 2]})", "c.json").error().context ==
          "c.json: houseVideos[1]");
    CHECK_FALSE(loadHouseVideos("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json has the video of every picture of 2DEvents.txt") {
    const auto videos = loadHouseVideos(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(videos.ok());
    CHECK(videos.value().names.size() == 118);
    CHECK(videos.value().of(45) == "stables");
}

TEST_CASE("data: every house of 2DEvents.txt has its video in anims/*.vid" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto videos = loadHouseVideos(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(videos.ok());
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto bytes = mm6r::data::unpackDataFile(icons.value().data("2devents.txt").value(), "2devents.txt");
    REQUIRE(bytes.ok());
    const auto table = mm6r::data::TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(bytes.value().data()), bytes.value().size()),
        "2devents.txt");
    REQUIRE(table.ok());
    const auto houses = mm6r::data::HouseTable::parse(table.value());
    std::vector<mm6r::data::VidArchive> archives;
    for (const char* name : {"Anims1.vid", "Anims2.vid"}) {
        auto vid = mm6r::data::VidArchive::open(*mm6r::test::dataPath() / "Anims" / name);
        REQUIRE(vid.ok());
        archives.push_back(std::move(vid).value());
    }
    std::size_t found = 0;
    std::size_t blank = 0;
    for (const auto& house : houses.houses()) {
        // 31 rows are blanks named "House", without a picture.
        if (house.picture == 0) {
            CHECK(house.name == "House");
            ++blank;
            continue;
        }
        const auto name = videos.value().of(house.picture);
        const bool there =
            std::ranges::any_of(archives, [&](const auto& vid) { return vid.find(name) != nullptr; });
        CHECK_MESSAGE(there, house.number, " ", house.name, " picture ", house.picture);
        found += there ? 1 : 0;
    }
    CHECK(blank == 31);
    CHECK(found + blank == houses.houses().size());
}
