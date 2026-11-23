// Corpus test: ddeclist.bin and dmonlist.bin parse, their sprites lead to
// dsft.bin groups, and the decorations and monsters of every indoor map
// resolve through them. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/blv.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/data/sprite_frames.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <ostream>
#include <string>
#include <vector>

#include "support/data_path.h"

using mm6r::data::DecorationList;
using mm6r::data::LodArchive;
using mm6r::data::MonsterList;
using mm6r::data::MonsterPose;
using mm6r::data::SpriteFrameTable;

namespace {

std::vector<std::byte> dataFile(const LodArchive& archive, const std::string& name) {
    auto bytes = mm6r::data::unpackDataFile(archive.data(name).value(), name);
    REQUIRE(bytes.ok());
    return std::move(bytes).value();
}

std::vector<std::byte> mapFile(const LodArchive& archive, const std::string& name) {
    auto bytes = mm6r::data::unpackMapEntry(archive.data(name).value(), name);
    REQUIRE(bytes.ok());
    return std::move(bytes).value();
}

} // namespace

TEST_CASE("data: decorations and monsters of every map resolve to sprite groups" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath() / "data";
    const auto icons = LodArchive::open(dir / "icons.lod");
    const auto games = LodArchive::open(dir / "games.lod");
    REQUIRE(icons.ok());
    REQUIRE(games.ok());
    const auto frames = SpriteFrameTable::parse(dataFile(icons.value(), "dsft.bin"));
    const auto decorations = DecorationList::parse(dataFile(icons.value(), "ddeclist.bin"));
    const auto monsters = MonsterList::parse(dataFile(icons.value(), "dmonlist.bin"));
    REQUIRE(frames.ok());
    REQUIRE(decorations.ok());
    REQUIRE(monsters.ok());
    CHECK(decorations.value().entries().size() == 230);
    CHECK(monsters.value().entries().size() == 173);

    // Every decoration's sprite is the first frame of a group.
    const auto all = frames.value().frames();
    for (const auto& desc : decorations.value().entries()) {
        REQUIRE(desc.spriteFrame < all.size());
        CHECK_MESSAGE(all[desc.spriteFrame].first(), desc.name);
    }
    // Every pose of every monster kind names a group, except the dead pose
    // of two kinds (open-questions.md).
    std::string missingPoses;
    for (const auto& desc : monsters.value().entries()) {
        for (std::size_t pose = 0; pose < 8; ++pose) {
            if (!frames.value().findGroup(desc.sprites[pose]).has_value()) {
                missingPoses += desc.name + ":" + std::to_string(pose) + " ";
            }
        }
        CHECK(desc.sprites[8].empty());
        CHECK(frames.value().findGroup(desc.sprite(MonsterPose::Standing)).has_value());
    }
    CHECK_MESSAGE(missingPoses == "SeaSerpentA:6 SeaSerpentC:6 ", missingPoses);

    std::size_t placed = 0;
    std::size_t resolved = 0;
    std::size_t monsterCount = 0;
    for (const auto& entry : games.value().entries()) {
        const std::string& name = entry.name;
        if (name.size() < 4 || name.substr(name.size() - 4) != ".blv") {
            continue;
        }
        const std::string stem = name.substr(0, name.size() - 4);
        const auto geometry = mm6r::data::parseBlv(mapFile(games.value(), name), name);
        REQUIRE(geometry.ok());
        for (const auto& decoration : geometry.value().decorations) {
            ++placed;
            resolved += decorations.value().find(decoration.name) != nullptr ? 1 : 0;
        }
        const auto state =
            mm6r::data::parseDlv(mapFile(games.value(), stem + ".dlv"), geometry.value(), stem + ".dlv");
        REQUIRE(state.ok());
        for (const auto& monster : state.value().monsters) {
            ++monsterCount;
            const auto* desc = monsters.value().byId(monster.kind);
            REQUIRE_MESSAGE(desc != nullptr, monster.name);
            CHECK(monster.position == monster.startPosition);
            CHECK(monster.sector > 0);
            CHECK(static_cast<std::size_t>(monster.sector) < geometry.value().sectors.size());
        }
    }
    INFO(resolved, " of ", placed, " decorations");
    CHECK(placed > 5000);
    CHECK(placed - resolved <= 15); // a few names are not in the table (open-questions.md)
    CHECK(monsterCount == 76);
}

TEST_CASE("data: the items on the ground of every map have their object kind and sprite group" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath() / "data";
    const auto icons = LodArchive::open(dir / "icons.lod");
    const auto games = LodArchive::open(dir / "games.lod");
    REQUIRE(icons.ok());
    REQUIRE(games.ok());
    const auto frames = SpriteFrameTable::parse(dataFile(icons.value(), "dsft.bin"));
    const auto objects = mm6r::data::ObjectList::parse(dataFile(icons.value(), "dobjlist.bin"));
    REQUIRE(frames.ok());
    REQUIRE(objects.ok());
    CHECK(objects.value().entries().size() == 232);
    std::size_t items = 0;
    std::size_t withKind = 0;
    std::size_t staleRecords = 0;
    for (const auto& entry : games.value().entries()) {
        const std::string& name = entry.name;
        if (name.size() < 4 || name.substr(name.size() - 4) != ".blv") {
            continue;
        }
        const std::string stem = name.substr(0, name.size() - 4);
        const auto geometry = mm6r::data::parseBlv(mapFile(games.value(), name), name);
        REQUIRE(geometry.ok());
        const auto state =
            mm6r::data::parseDlv(mapFile(games.value(), stem + ".dlv"), geometry.value(), stem + ".dlv");
        REQUIRE(state.ok());
        for (const auto& object : state.value().objects) {
            ++items;
            // A few have no kind (0); the rest name it by id, and by record
            // too, which in a few is one record off (the id agrees with the item).
            if (object.kind == 0) {
                continue;
            }
            ++withKind;
            const auto* desc = objects.value().byId(object.kind);
            REQUIRE(desc != nullptr);
            REQUIRE(object.descriptor < objects.value().entries().size());
            staleRecords += &objects.value().entries()[object.descriptor] == desc ? 0 : 1;
            REQUIRE(desc->spriteFrame < frames.value().frames().size());
            CHECK(frames.value().frames()[desc->spriteFrame].first());
        }
    }
    CHECK(items > 200);
    CHECK(items - withKind <= 3);
    CHECK(staleRecords <= 20);
}
