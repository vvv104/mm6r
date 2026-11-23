#include "mm6r/data/house_table.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/data/vid_archive.h"
#include "mm6r/rules/house_pictures.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <ostream>
#include <string_view>
#include <utility>
#include <vector>

#include "support/data_path.h"

using mm6r::rules::loadHousePictures;
using mm6r::rules::parseHousePictures;

namespace {

std::filesystem::path rulesFile() {
    return std::filesystem::path(MM6R_RULES_DIR) / "mm6.json";
}

} // namespace

TEST_CASE("parseHousePictures numbers the pictures from 1") {
    const auto pictures = parseHousePictures(
        R"({"housePictures": [{"video": "first", "panel": 3, "portrait": 501},
                              {"video": "second", "panel": 4, "portrait": 0}]})",
        "test.json");
    REQUIRE(pictures.ok());
    REQUIRE(pictures.value().of(1) != nullptr);
    CHECK(pictures.value().of(1)->video == "first");
    CHECK(pictures.value().of(1)->panel == 3);
    CHECK(pictures.value().of(1)->portrait == 501);
    REQUIRE(pictures.value().of(2) != nullptr);
    CHECK(pictures.value().of(2)->video == "second");
    CHECK(pictures.value().of(2)->portrait == 0);
    CHECK(pictures.value().of(0) == nullptr);
    CHECK(pictures.value().of(3) == nullptr);
    CHECK(parseHousePictures(R"({"travel": {}})", "test.json").value().pictures.empty());
}

TEST_CASE("parseHousePictures names what is wrong") {
    CHECK(parseHousePictures("{", "a.json").error().context == "a.json");
    CHECK(parseHousePictures(R"({"housePictures": {}})", "b.json").error().context ==
          "b.json: housePictures");
    CHECK(
        parseHousePictures(R"({"housePictures": [{"video": "a", "panel": 1, "portrait": 2}, "b"]})", "c.json")
            .error()
            .context == "c.json: housePictures[1]");
    CHECK(parseHousePictures(R"({"housePictures": [{"video": "a", "panel": "1", "portrait": 2}]})", "d.json")
              .error()
              .context == "d.json: housePictures[0]");
    CHECK(
        parseHousePictures(R"({"housePictures": [{"panel": 1, "portrait": 2}]})", "e.json").error().context ==
        "e.json: housePictures[0]");
    CHECK_FALSE(loadHousePictures("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json has every picture of 2DEvents.txt") {
    const auto pictures = loadHousePictures(rulesFile());
    REQUIRE(pictures.ok());
    CHECK(pictures.value().pictures.size() == 118);
    REQUIRE(pictures.value().of(45) != nullptr);
    CHECK(pictures.value().of(45)->video == "stables");
    // The panels are EVPAN001-055; a proprietor's portrait is NPC<n>, or none.
    for (const auto& picture : pictures.value().pictures) {
        CHECK(picture.panel >= 1);
        CHECK(picture.panel <= 55);
        CHECK(picture.portrait >= 0);
    }
}

TEST_CASE("data: every house of 2DEvents.txt has its video in anims/*.vid" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto pictures = loadHousePictures(rulesFile());
    REQUIRE(pictures.ok());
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
        const auto* picture = pictures.value().of(house.picture);
        REQUIRE(picture != nullptr);
        const bool there = std::ranges::any_of(
            archives, [&](const auto& vid) { return vid.find(picture->video) != nullptr; });
        CHECK_MESSAGE(there, house.number, " ", house.name, " picture ", house.picture);
        found += there ? 1 : 0;
    }
    CHECK(blank == 31);
    CHECK(found + blank == houses.houses().size());
}

TEST_CASE("data: every panel and proprietor's portrait of rules/mm6.json is in icons.lod" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto pictures = loadHousePictures(rulesFile());
    REQUIRE(pictures.ok());
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    for (const auto& picture : pictures.value().pictures) {
        CHECK_MESSAGE(icons.value().data(std::format("evpan{:03}", picture.panel)).ok(), picture.video);
        if (picture.portrait != 0) {
            CHECK_MESSAGE(icons.value().data(std::format("npc{:03}", picture.portrait)).ok(), picture.video);
        }
    }
}
