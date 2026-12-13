// writeDlv and writeDdm give back what parseDlv and parseDdm read: on the
// initial states of every map and on those of the original's saves.

#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "support/data_path.h"

using mm6r::data::LodArchive;

TEST_CASE("writeDdm writes what changed over the records and keeps the rest") {
    mm6r::data::DdmMap map;
    map.header[5] = std::byte{7};
    auto& monster = map.monsters.emplace_back();
    monster.raw[0x100] = std::byte{0x5A}; // not understood
    monster.raw[40 + 1] = std::byte{1};
    monster.raw[8] = std::byte{0x11}; // behind the name's end
    monster.name = "Goblin";
    monster.hitPoints = 13;
    monster.kind = 4;
    monster.hostility = 2;
    monster.cornered = true;
    monster.position = {100, -200, 300};
    monster.aiState = 5;
    monster.spells[8] = {.expires = 777, .power = 3, .mastery = 2};
    auto& object = map.objects.emplace_back();
    object.raw[99] = std::byte{0x66};
    object.item = 64;
    object.position = {-1, 2, -3};
    auto& chest = map.chests.emplace_back();
    chest.type = 3;
    chest.flags = 1;
    chest.inventory[139] = -5;
    map.eventVariables[199] = std::byte{9};
    map.time[0] = std::byte{4};

    const auto bytes = mm6r::data::writeDdm(map);
    const auto again = mm6r::data::parseDdm(bytes, "a.ddm");
    REQUIRE(again.ok());
    const auto& one = again.value().monsters.at(0);
    CHECK(one.name == "Goblin");
    CHECK(one.hitPoints == 13);
    CHECK(one.kind == 4);
    CHECK(one.hostility == 2);
    CHECK(one.cornered);
    CHECK(one.position[1] == -200);
    CHECK(one.aiState == 5);
    CHECK(one.spells[8].expires == 777);
    CHECK(one.raw[0x100] == std::byte{0x5A});
    CHECK(one.raw[8] == std::byte{0x11});
    CHECK(again.value().objects.at(0).item == 64);
    CHECK(again.value().objects.at(0).position[2] == -3);
    CHECK(again.value().objects.at(0).raw[99] == std::byte{0x66});
    CHECK(again.value().chests.at(0).flags == 1);
    CHECK(again.value().chests.at(0).inventory[139] == -5);
    CHECK(again.value().header[5] == std::byte{7});
    CHECK(again.value().eventVariables[199] == std::byte{9});
    CHECK(again.value().time[0] == std::byte{4});
}

namespace {

std::string lower(std::string text) {
    std::ranges::transform(text, text.begin(), [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    });
    return text;
}

// Reads and writes every map state of `archive`; how many there are.
int sameStates(const LodArchive& archive, const LodArchive& games) {
    int states = 0;
    for (const auto& entry : archive.entries()) {
        const auto name = lower(entry.name);
        const bool indoor = name.ends_with(".dlv");
        if (!indoor && !name.ends_with(".ddm")) {
            continue;
        }
        CAPTURE(name);
        const auto bytes = mm6r::data::unpackMapEntry(archive.data(entry), name);
        REQUIRE(bytes.ok());
        std::vector<std::byte> written;
        if (indoor) {
            // The geometry of a map once for all the saves.
            static std::map<std::string, mm6r::data::BlvMap> known;
            const auto blv = name.substr(0, name.size() - 4) + ".blv";
            if (!known.contains(blv)) {
                const auto packed = games.data(blv);
                REQUIRE(packed.ok());
                auto geometry =
                    mm6r::data::parseBlv(mm6r::data::unpackMapEntry(packed.value(), blv).value(), blv);
                REQUIRE(geometry.ok());
                known.emplace(blv, std::move(geometry).value());
            }
            const auto map = mm6r::data::parseDlv(bytes.value(), known.at(blv), name);
            REQUIRE(map.ok());
            written = mm6r::data::writeDlv(map.value());
        } else {
            const auto map = mm6r::data::parseDdm(bytes.value(), name);
            REQUIRE(map.ok());
            written = mm6r::data::writeDdm(map.value());
        }
        REQUIRE(written.size() == bytes.value().size());
        const auto differ = std::ranges::mismatch(written, bytes.value()).in1 - written.begin();
        CHECK(differ == static_cast<std::ptrdiff_t>(written.size()));
        ++states;
    }
    return states;
}

} // namespace

TEST_CASE("data: the initial state of every map is written as it was read" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto games = LodArchive::open(*mm6r::test::dataPath() / "data" / "games.lod");
    REQUIRE(games.ok());
    CHECK(sameStates(games.value(), games.value()) == 67);
}

TEST_CASE("saves: the state of every map of the original's saves is written as it was read" *
          doctest::skip(!mm6r::test::hasSaves() || !mm6r::test::hasData())) {
    const auto games = LodArchive::open(*mm6r::test::dataPath() / "data" / "games.lod");
    REQUIRE(games.ok());
    int saves = 0;
    for (const auto& file : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (file.path().extension() != ".mm6") {
            continue;
        }
        const auto name = file.path().filename().string();
        CAPTURE(name);
        const auto save = LodArchive::open(file.path());
        REQUIRE(save.ok());
        CHECK(sameStates(save.value(), games.value()) == 67);
        ++saves;
    }
    CHECK(saves > 0);
}
