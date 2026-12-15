// World::exportMaps against the saves of the original: a map of a save the
// party enters goes back as it came.

#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/monster_table.h"
#include "mm6r/data/party_save.h"
#include "mm6r/data/tab_table.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/world.h"
#include "mm6r/rules/monster_acts.h"
#include "mm6r/rules/monster_record.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "support/data_path.h"

using mm6r::data::LodArchive;
using mm6r::game::World;

namespace {

std::string lower(std::string text) {
    std::ranges::transform(text, text.begin(), [](char c) {
        return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
    });
    return text;
}

bool sameItem(const mm6r::data::SavedItem& one, const mm6r::data::SavedItem& other) {
    return one.number == other.number && one.bonus == other.bonus && one.special == other.special &&
           one.charges == other.charges && one.flags == other.flags;
}

// What both kinds of map keep.
template <typename State>
void checkSame(const State& out, const State& in) {
    CHECK(mm6r::data::mapMadeOn(out.header) == mm6r::data::mapMadeOn(in.header));
    CHECK(mm6r::data::timesMapMade(out.header) == mm6r::data::timesMapMade(in.header));
    REQUIRE(out.monsters.size() == in.monsters.size());
    for (std::size_t i = 0; i < in.monsters.size(); ++i) {
        CAPTURE(i);
        CHECK(out.monsters[i].name == in.monsters[i].name);
        CHECK(out.monsters[i].hitPoints == in.monsters[i].hitPoints);
        CHECK(out.monsters[i].position[0] == in.monsters[i].position[0]);
        CHECK(out.monsters[i].position[1] == in.monsters[i].position[1]);
        // The numbers of its kind it carries with it.
        CHECK(std::ranges::equal(std::span(out.monsters[i].raw).subspan(0x34, 0x3C),
                                 std::span(in.monsters[i].raw).subspan(0x34, 0x3C)));
    }
    // An object without a kind and an item is an empty place of the exe's.
    std::vector<mm6r::data::DlvObject> lying;
    std::ranges::copy_if(in.objects, std::back_inserter(lying),
                         [](const auto& object) { return object.kind != 0 || object.item != 0; });
    REQUIRE(out.objects.size() == lying.size());
    for (std::size_t i = 0; i < lying.size(); ++i) {
        CHECK(out.objects[i].position == lying[i].position);
        CHECK(sameItem(mm6r::data::objectItem(out.objects[i]), mm6r::data::objectItem(lying[i])));
    }
    REQUIRE(out.chests.size() == in.chests.size());
    for (std::size_t i = 0; i < in.chests.size(); ++i) {
        CAPTURE(i);
        CHECK(out.chests[i].flags == in.chests[i].flags);
        // Its items as they were; a random one (-level) made as the map
        // loaded (read from the exe), more of it in the slots left empty.
        constexpr std::size_t kSlot = 28;
        for (std::size_t slot = 0; slot < in.chests[i].items.size() / kSlot; ++slot) {
            CAPTURE(slot);
            const auto number = [&](const auto& items) {
                std::int32_t value = 0;
                std::memcpy(&value, items.data() + (slot * kSlot), sizeof(value));
                return value;
            };
            const auto was = number(in.chests[i].items);
            if (was < 0) {
                CHECK(number(out.chests[i].items) >= 0);
            } else if (was > 0) {
                CHECK(std::ranges::equal(std::span(out.chests[i].items).subspan(slot * kSlot, kSlot),
                                         std::span(in.chests[i].items).subspan(slot * kSlot, kSlot)));
            }
        }
        // What lies behind the cells of its picture is not ours.
        CHECK(std::ranges::equal(std::span(out.chests[i].inventory).first(81),
                                 std::span(in.chests[i].inventory).first(81)));
    }
}

} // namespace

TEST_CASE("saves: a map of the original's saves entered goes back as it came" *
          doctest::skip(!mm6r::test::hasSaves() || !mm6r::test::hasData())) {
    const auto games = LodArchive::open(*mm6r::test::dataPath() / "data" / "games.lod");
    REQUIRE(games.ok());
    auto opened = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(opened.ok());
    auto& maps = opened.value();
    int visited = 0;
    for (const auto& file : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (file.path().extension() != ".mm6") {
            continue;
        }
        const auto saveName = file.path().filename().string();
        CAPTURE(saveName);
        auto archive = LodArchive::open(file.path());
        REQUIRE(archive.ok());
        const auto save = std::make_shared<const LodArchive>(std::move(archive).value());
        maps.setSaved(save);
        const auto party = mm6r::data::parsePartySave(save->data("party.bin").value(), saveName);
        REQUIRE(party.ok());
        for (const auto& entry : save->entries()) {
            const auto name = lower(entry.name);
            const bool inside = name.ends_with(".dlv");
            if (!inside && !name.ends_with(".ddm")) {
                continue;
            }
            const auto bytes = mm6r::data::unpackMapEntry(save->data(entry), name);
            REQUIRE(bytes.ok());
            if (mm6r::data::mapMadeOn(bytes.value()) == 0) {
                continue;
            }
            CAPTURE(name);
            World world(maps, {});
            world.clock().setTicks(party.value().ticks);
            const auto stem = name.substr(0, name.size() - 4);
            REQUIRE(world.enter(stem + (inside ? ".blv" : ".odm"), mm6r::game::Placement{}).ok());
            const auto out = world.exportMaps();
            REQUIRE(out.size() == 1);
            CHECK(out[0].name == name);
            if (inside) {
                const auto blv = stem + ".blv";
                const auto geometry = mm6r::data::parseBlv(
                    mm6r::data::unpackMapEntry(games.value().data(blv).value(), blv).value(), blv);
                REQUIRE(geometry.ok());
                const auto after = mm6r::data::parseDlv(out[0].bytes, geometry.value(), name);
                const auto before = mm6r::data::parseDlv(bytes.value(), geometry.value(), name);
                REQUIRE(after.ok());
                REQUIRE(before.ok());
                checkSame(after.value(), before.value());
                for (std::size_t d = 0; d < before.value().doors.size(); ++d) {
                    CHECK(after.value().doors[d].state == before.value().doors[d].state);
                }
            } else {
                const auto after = mm6r::data::parseDdm(out[0].bytes, name);
                const auto before = mm6r::data::parseDdm(bytes.value(), name);
                REQUIRE(after.ok());
                REQUIRE(before.ok());
                checkSame(after.value(), before.value());
            }
            ++visited;
        }
    }
    MESSAGE(visited, " maps visited");
    CHECK(visited > 0);
}

TEST_CASE("saves: the record of a monster that came at a spawn point is written as the exe writes it" *
          doctest::skip(!mm6r::test::hasSaves() || !mm6r::test::hasData())) {
    const auto icons = LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto text = mm6r::data::unpackDataFile(icons.value().data("monsters.txt").value(), "monsters.txt");
    REQUIRE(text.ok());
    const auto table = mm6r::data::TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(text.value().data()), text.value().size()),
        "monsters.txt");
    REQUIRE(table.ok());
    const auto kinds = mm6r::data::MonsterTable::parse(table.value());
    std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    const std::string json{std::istreambuf_iterator<char>(file), {}};
    const auto records = mm6r::rules::parseMonsterRecordRules(json, "mm6.json");
    const auto acts = mm6r::rules::parseMonsterActs(json, "mm6.json");
    REQUIRE(records.ok());
    REQUIRE(acts.ok());
    std::map<std::size_t, int> wrong; // by where in the record
    int compared = 0;
    for (const auto& one : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (one.path().extension() != ".mm6") {
            continue;
        }
        const auto save = LodArchive::open(one.path());
        REQUIRE(save.ok());
        for (const auto& entry : save.value().entries()) {
            const auto name = lower(entry.name);
            if (!name.ends_with(".ddm")) {
                continue;
            }
            const auto bytes = mm6r::data::unpackMapEntry(save.value().data(entry), name);
            REQUIRE(bytes.ok());
            const auto map = mm6r::data::parseDdm(bytes.value(), name);
            REQUIRE(map.ok());
            for (const auto& monster : map.value().monsters) {
                // The exe numbers those it makes; those of the maps are not.
                constexpr std::size_t kId = 0x76;
                const auto* kind = kinds.byNumber(monster.kind);
                if (monster.raw[kId] == std::byte{0} || kind == nullptr) {
                    continue;
                }
                std::vector<std::byte> written(monster.raw.begin(), monster.raw.end());
                mm6r::rules::writeKindRecord(records.value(), acts.value().missiles.spellWords, *kind,
                                             written);
                for (std::size_t at = mm6r::rules::kMonsterRecordFrom; at < mm6r::rules::kMonsterNumbersTo;
                     ++at) {
                    // Its hostility changes in play.
                    constexpr std::size_t kHostility = 0x3E;
                    wrong[at] += at != kHostility && written[at] != monster.raw.at(at) ? 1 : 0;
                }
                ++compared;
            }
        }
    }
    for (const auto& [at, count] : wrong) {
        CAPTURE(at);
        CHECK(count == 0);
    }
    MESSAGE(compared, " monsters of spawn points");
    CHECK(compared > 0);
}
