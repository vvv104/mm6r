#include "mm6r/assets/asset_catalog.h"
#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/item_table.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/party_save.h"
#include "mm6r/data/people_save.h"
#include "mm6r/game/aim.h"
#include "mm6r/game/outdoor_grid.h"
#include "mm6r/game/party_motion.h"
#include "mm6r/game/world.h"
#include "mm6r/render/portal_visibility.h"
#include "mm6r/rules/chests.h"
#include "mm6r/rules/clock.h"
#include "mm6r/rules/decorations.h"
#include "mm6r/rules/inventory.h"
#include "mm6r/rules/journeys.h"
#include "mm6r/rules/monster_acts.h"
#include "mm6r/rules/new_game.h"
#include "mm6r/rules/party_creation.h"
#include "mm6r/rules/ruleset.h"
#include "mm6r/rules/shop.h"
#include "mm6r/rules/turns.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <ostream>
#include <random>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/data_path.h"
#include "support/dlv_writer.h"
#include "support/lod_builder.h"
#include "support/object_tables.h"
#include "support/terrain_tiles.h"

using mm6r::Vec3;
using mm6r::core::Result;
using mm6r::game::Placement;
using mm6r::game::World;

namespace {

// A clock that runs at the original's pace, nothing else of a calendar.
mm6r::rules::Clock runningClock() {
    mm6r::rules::Clock clock;
    clock.gameSecondsPerRealSecond = 30.0f;
    return clock;
}

constexpr mm6r::rules::Travel kTravel{.edge = 22528.0f, .wrap = 45056.0f, .days = 5, .dialog = 8};

// The numbers of the items in the bag and the hand of `world`.
std::vector<std::int32_t> bagNumbers(const World& world) {
    std::vector<std::int32_t> numbers;
    for (const auto& item : world.bag()) {
        numbers.push_back(item.number);
    }
    if (world.held()) {
        numbers.push_back(world.held()->number);
    }
    return numbers;
}

// The texts of what the world said since the last call.
std::vector<std::string> said(World& world) {
    std::vector<std::string> texts;
    for (auto& message : world.takeMessages()) {
        texts.push_back(std::move(message.text));
    }
    return texts;
}

// Serves empty maps under the names it is given and records what was asked.
class FakeMaps final : public mm6r::game::MapSource {
public:
    std::vector<std::string> outdoorNames{"oute3", "outd3", "oute2", "outd2"};
    std::vector<std::string> indoorNames{"d01"};
    std::vector<std::string> waterMaps;                        // served as all water
    std::function<void(mm6r::data::OdmMap&)> shapeLand;        // changes the outdoor maps, if set
    mm6r::data::IndoorMapFiles indoorMap;                      // served for every indoor name
    std::vector<mm6r::data::OdmModel> models;                  // added to every land map
    std::vector<mm6r::data::BlvDecoration> outdoorDecorations; // likewise
    std::vector<mm6r::data::BlvSpawn> outdoorSpawns;           // likewise
    mm6r::data::DdmMap savedLand;                              // the state of every land map in a save
    mutable std::vector<std::string> requests;
    mm6r::data::TileTable tileTable = mm6r::test::landAndWaterTiles();

    mm6r::data::DecorationList decorationKinds;
    mm6r::data::HouseTable houseTable;
    mm6r::data::NumberedText globalText;

    [[nodiscard]] const mm6r::data::HouseTable& houses() const noexcept override { return houseTable; }
    [[nodiscard]] const mm6r::data::NumberedText& text() const noexcept override { return globalText; }

    mm6r::data::NpcTable npcTable;
    mm6r::data::NumberedText topicTable;
    mm6r::game::MapScript talkScript;
    [[nodiscard]] const mm6r::data::NpcTable& npcs() const noexcept override { return npcTable; }
    [[nodiscard]] const mm6r::data::NumberedText& topics() const noexcept override { return topicTable; }
    mm6r::data::NumberedText questTable;
    [[nodiscard]] const mm6r::data::NumberedText& quests() const noexcept override { return questTable; }
    [[nodiscard]] const mm6r::game::MapScript& talk() const noexcept override { return talkScript; }
    Street streetTables;
    [[nodiscard]] const Street& street() const noexcept override { return streetTables; }

    mm6r::data::ItemTable itemTable;
    mm6r::data::ObjectList objectKinds;
    [[nodiscard]] const mm6r::data::ItemTable& items() const noexcept override { return itemTable; }
    [[nodiscard]] const mm6r::data::ObjectList& objects() const noexcept override { return objectKinds; }
    mm6r::game::ItemBonusTables bonusTables;
    [[nodiscard]] const mm6r::game::ItemBonusTables& itemBonuses() const noexcept override {
        return bonusTables;
    }

    [[nodiscard]] const mm6r::data::TileTable& tiles() const noexcept override { return tileTable; }
    [[nodiscard]] const mm6r::data::DecorationList& decorations() const noexcept override {
        return decorationKinds;
    }

    [[nodiscard]] Result<mm6r::data::IndoorMapFiles> indoor(std::string_view name) const override {
        requests.emplace_back(name);
        for (const auto& known : indoorNames) {
            if (known == name) {
                return indoorMap;
            }
        }
        return mm6r::core::makeError("no such map", std::string(name));
    }

    [[nodiscard]] Result<mm6r::data::OutdoorMapFiles> outdoor(std::string_view name) const override {
        requests.emplace_back(name);
        for (const auto& known : waterMaps) {
            if (known == name) {
                return mm6r::data::OutdoorMapFiles{.geometry = mm6r::test::terrainOf(1), .state = {}};
            }
        }
        for (const auto& known : outdoorNames) {
            if (known == name) {
                mm6r::data::OutdoorMapFiles land{.geometry = mm6r::test::terrainOf(0), .state = {}};
                land.geometry.models = models;
                land.geometry.decorations = outdoorDecorations;
                land.geometry.spawns = outdoorSpawns;
                land.state = savedLand;
                if (shapeLand) {
                    shapeLand(land.geometry);
                }
                return land;
            }
        }
        return mm6r::core::makeError("no such map", std::string(name));
    }
    [[nodiscard]] Result<mm6r::data::OutdoorMapFiles> outdoorAnew(std::string_view name) const override {
        auto land = outdoor(name);
        if (land) {
            land.value().state = {};
        }
        return land;
    }

    // Scripts by map name; other maps have none.
    std::vector<std::pair<std::string, mm6r::game::MapScript>> scripts;

    [[nodiscard]] Result<mm6r::game::MapScript> script(std::string_view name) const override {
        for (const auto& [known, script] : scripts) {
            if (known == name) {
                return script;
            }
        }
        return mm6r::game::MapScript{};
    }
};

// A record of a map script: event, step, opcode, argument bytes.
// Takes everything out of the chest the party has open, and closes it.
void takeAll(World& world) {
    while (world.openedChest() != nullptr && !world.openedChest()->items.empty()) {
        const auto item = world.takeFromChest(world.openedChest()->items[0].cell);
        if (!item) {
            break;
        }
        world.putAway(*item);
    }
    world.closeChest();
}

void addRecord(std::vector<std::byte>& bytes, std::uint16_t event, std::uint8_t step, mm6r::data::EvtOp op,
               std::initializer_list<int> args) {
    bytes.push_back(static_cast<std::byte>(4 + args.size()));
    bytes.push_back(static_cast<std::byte>(event & 0xFFU));
    bytes.push_back(static_cast<std::byte>(event >> 8U));
    bytes.push_back(static_cast<std::byte>(step));
    bytes.push_back(static_cast<std::byte>(op));
    for (const int value : args) {
        bytes.push_back(static_cast<std::byte>(value));
    }
}

// A wall at x = 0 facing +x, y -100..100, z 0..200: face 0, the leaf of door
// id 3, with event 5 through its extra; `attributes` on the face.
mm6r::data::IndoorMapFiles doorRoom(std::uint32_t attributes) {
    mm6r::data::IndoorMapFiles room;
    for (const auto& v :
         {std::array<std::int16_t, 3>{0, -100, 0}, {0, 100, 0}, {0, 100, 200}, {0, -100, 200}}) {
        mm6r::data::BlvVertex vertex;
        vertex.x = v[0];
        vertex.y = v[1];
        vertex.z = v[2];
        room.geometry.vertices.push_back(vertex);
    }
    mm6r::data::BlvFace wall;
    wall.vertices = {0, 1, 2, 3};
    wall.normal = {65536, 0, 0};
    wall.attributes = attributes;
    wall.extra = 1;
    room.geometry.faces = {wall};
    room.geometry.faceExtras.resize(2);
    room.geometry.faceExtras[1].event = 5;

    mm6r::data::DlvDoor door;
    door.id = 3;
    door.direction = {0, 0, 65536};
    door.moveLength = 150;
    door.openSpeed = 100;
    door.closeSpeed = 100;
    door.vertices = {0, 1, 2, 3};
    door.faces = {0};
    for (const auto id : door.vertices) {
        door.xOffsets.push_back(room.geometry.vertices[id].x);
        door.yOffsets.push_back(room.geometry.vertices[id].y);
        door.zOffsets.push_back(room.geometry.vertices[id].z);
    }
    room.state.doors.push_back(door);
    return room;
}

// Event 5: hint "Door", open door 3, say "It opens".
mm6r::game::MapScript doorScript() {
    using mm6r::data::EvtOp;
    std::vector<std::byte> bytes;
    addRecord(bytes, 5, 0, EvtOp::Hint, {0});
    addRecord(bytes, 5, 0, EvtOp::SetDoorState, {3, 1});
    addRecord(bytes, 5, 1, EvtOp::StatusText, {1, 0, 0, 0});
    addRecord(bytes, 5, 2, EvtOp::Exit, {0});
    return {.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
            .strings = {"Door", "It opens"}};
}

} // namespace

TEST_CASE("World runs the event of a clickable face and shows its hint") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
    maps.scripts.emplace_back("d01", doorScript());
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());

    const Vec3 eye(100.0f, 0.0f, 100.0f);
    const Vec3 west(-1.0f, 0.0f, 0.0f);
    CHECK(world.hint(eye, west, 384.0f) == "Door");
    CHECK(world.hint(eye, west, 50.0f) == "Door"); // named at any distance
    CHECK_FALSE(world.act(eye, west, 50.0f));      // but out of reach
    CHECK(world.act(eye, west, 384.0f));
    CHECK(world.doors()->state(0) == mm6r::game::DoorState::Opening);
    CHECK(said(world) == std::vector<std::string>{"It opens"});
    CHECK(said(world).empty());
}

TEST_CASE("World ignores faces that are not clickable") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    maps.scripts.emplace_back("d01", doorScript());
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK_FALSE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK_FALSE(world.hint({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f).has_value());
    CHECK(world.doors()->state(0) == mm6r::game::DoorState::Closed);
}

TEST_CASE("World runs the events of a map that run when it loads") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    std::vector<std::byte> bytes;
    addRecord(bytes, 9, 0, EvtOp::OnLoadMap, {0});
    addRecord(bytes, 9, 1, EvtOp::SetDoorState, {3, 2});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(world.doors()->state(0) == mm6r::game::DoorState::Opening);
}

TEST_CASE("World runs only what follows OnLoadMap as a map loads, the rest on a click") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    // As the sword in the stone of New Sorpigal: what clicking it does, up to
    // Exit, then what runs as the map loads.
    std::vector<std::byte> bytes;
    addRecord(bytes, 9, 0, EvtOp::SetDoorState, {3, 2});
    addRecord(bytes, 9, 1, EvtOp::StatusText, {0, 0, 0, 0});
    addRecord(bytes, 9, 2, EvtOp::Exit, {0});
    addRecord(bytes, 9, 3, EvtOp::OnLoadMap, {0});
    addRecord(bytes, 9, 4, EvtOp::Exit, {0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {"It won't budge"}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(world.doors()->state(0) == mm6r::game::DoorState::Closed);
    CHECK(said(world).empty());
    world.runEvent(9);
    CHECK(world.doors()->state(0) == mm6r::game::DoorState::Opening);
    CHECK(said(world) == std::vector<std::string>{"It won't budge"});
}

TEST_CASE("game: the spells' texts come with their quotes as the game shows them" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    for (const auto& spell : maps.value().spells().spells()) {
        CAPTURE(spell.name);
        for (const auto& what : spell.byMastery) {
            CAPTURE(what);
            CHECK(what.find(R"("")") == std::string::npos);
        }
    }
}

TEST_CASE("game: nothing is clicked as New Sorpigal loads" * doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enterAtStart("OutE3.Odm").ok());
    // Its apple trees and the sword in the stone have what loading runs after
    // what clicking them does.
    CHECK(said(world).empty());
}

TEST_CASE("game: the barrels of New Sorpigal hold what the exe gives them" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    auto contents = mm6r::rules::parseDecorationContents(text, "mm6.json");
    REQUIRE(contents.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enterAtStart("OutE3.Odm").ok());
    world.setDecorationContents(contents.value());
    // Its four barrels, each empty or of one of the seven liquids, named
    // by npctopic.txt ("Empty Barrel", "Barrel of Red liquid" ...).
    const auto& decorations = world.outdoor()->geometry.decorations;
    int barrels = 0;
    for (std::size_t index = 0; index < decorations.size(); ++index) {
        if (decorations[index].name != "Barrel") {
            continue;
        }
        ++barrels;
        const auto event = world.decorationEvent(index);
        REQUIRE(event.has_value());
        CHECK(*event >= 410u);
        CHECK(*event <= 417u);
        CHECK(world.topic(*event).find("Barrel") != std::string_view::npos);
    }
    CHECK(barrels == 4);
}

TEST_CASE("game: the message scrolls have their texts of Scroll.txt" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    // The Letter the first character starts with (rules/mm6.json), a text of paragraphs.
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto creation = mm6r::rules::parsePartyCreation(text, "mm6.json");
    REQUIRE(creation.ok());
    REQUIRE_FALSE(creation.value().startItems.leader.empty());
    const auto letter =
        maps.value().scrolls().at(static_cast<std::size_t>(creation.value().startItems.leader[0]));
    CHECK(letter.size() > 100);
    CHECK(letter.find('\n') != std::string_view::npos);
}

TEST_CASE("game: merchants say what Merchant.txt has" * doctest::skip(!mm6r::test::hasData())) {
    using Row = mm6r::game::MapSource::MerchantRow;
    using Column = mm6r::game::MapSource::MerchantColumn;
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    // As the Knife Shoppe said them (measured): the offer without Merchant, a
    // shop of another kind refusing.
    CHECK(maps.value().merchantSays(Row::NoSkill, Column::Buy).starts_with("An excellent choice!"));
    CHECK(maps.value().merchantSays(Row::NoSkill, Column::Buy).find("%27") != std::string_view::npos);
    CHECK(maps.value().merchantSays(Row::WrongKind, Column::Sell).starts_with("Sorry, I am a %28."));
    CHECK(maps.value().merchantSays(Row::Skill, Column::Sell).starts_with("Usually I try to buy"));
}

TEST_CASE("game: the descriptions the labels of the character window tell" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    // Might to Skill Points; each class; Staff to Learning, with its masteries.
    REQUIRE(maps.value().statDescriptions().size() == 25);
    CHECK(maps.value().statDescriptions()[0].starts_with("Might"));
    CHECK(maps.value().classDescriptions().size() == maps.value().classNames().size());
    CHECK(maps.value().classDescriptions()[0].starts_with("The Knight"));
    REQUIRE(maps.value().skillDescriptions().size() == 31);
    CHECK(maps.value().skillDescriptions()[0][0].starts_with("A staff"));
    CHECK(!maps.value().skillDescriptions()[0][3].empty());
}

TEST_CASE("World clicks the faces of buildings and decorations with events") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    // A building wall at x = 0 facing +x (event 6) and, behind the party to the
    // east, a well (event 7) of a kind 60 wide and 100 high.
    mm6r::data::OdmModel house;
    house.vertices = {{0, -100, 0}, {0, 100, 0}, {0, 100, 200}, {0, -100, 200}};
    mm6r::data::OdmFace wall;
    wall.vertices = {0, 1, 2, 3};
    wall.normal = {65536, 0, 0};
    wall.attributes = mm6r::data::OdmFace::kClickable;
    wall.event = 6;
    house.faces = {wall};
    maps.models = {house};
    mm6r::data::BlvDecoration well;
    well.name = "well";
    well.position = {400, 0, 0};
    well.unknown14[1] = 7;
    maps.outdoorDecorations = {well};
    const auto kinds = mm6r::data::DecorationList::parse(
        mm6r::test::decorationList({{.name = "well", .height = 100, .radius = 60}}));
    REQUIRE(kinds.ok());
    maps.decorationKinds = kinds.value();

    std::vector<std::byte> bytes;
    addRecord(bytes, 6, 0, EvtOp::Hint, {0});
    addRecord(bytes, 6, 0, EvtOp::StatusText, {0, 0, 0, 0});
    addRecord(bytes, 7, 0, EvtOp::Hint, {1});
    addRecord(bytes, 7, 0, EvtOp::StatusText, {1, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {"Shop", "Well"}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());

    const Vec3 eye(200.0f, 0.0f, 50.0f);
    CHECK(world.hint(eye, {-1.0f, 0.0f, 0.0f}, 384.0f) == "Shop");
    CHECK(world.hint(eye, {1.0f, 0.0f, 0.0f}, 384.0f) == "Well");
    CHECK_FALSE(world.hint(eye, {0.0f, 1.0f, 0.0f}, 384.0f).has_value());
    CHECK(world.pointed(eye, {-1.0f, 0.0f, 0.0f}, 384.0f).distance == doctest::Approx(200.0f));
    CHECK(world.pointed(eye, {0.0f, 1.0f, 0.0f}, 384.0f).distance == std::numeric_limits<float>::infinity());
    // The building at a place of the map, from above (the minimap).
    const auto shop = world.buildingsAt({0.0f, 50.0f});
    REQUIRE(shop.size() == 1);
    CHECK(shop[0].hint == "Shop");
    CHECK_FALSE(shop[0].house.has_value());
    CHECK(world.buildingsAt({0.0f, 150.0f}).empty());
    CHECK(world.act(eye, {1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(said(world) == std::vector<std::string>{"Well"});

    // The trigger looking east from high above the well: its column, 100
    // high, is below the box; its picture as drawn, 600 high, is in it.
    World::TriggerView east{.eye = {200.0f, 0.0f, 400.0f},
                            .forward = {1.0f, 0.0f, 0.0f},
                            .across = 0.2f,
                            .up = 0.2f,
                            .down = 0.2f};
    CHECK_FALSE(world.actNearest(east, 512.0f));
    east.decorationPicture = [](std::size_t index) -> std::optional<World::Extent> {
        return index == 0 ? std::optional(World::Extent{
                                .centre = {400.0f, 0.0f, 300.0f}, .radius = 60.0f, .halfHeight = 300.0f})
                          : std::nullopt;
    };
    CHECK(world.actNearest(east, 512.0f));
    CHECK(said(world) == std::vector<std::string>{"Well"});
    // Its column too, when the box reaches further down than up.
    east.decorationPicture = nullptr;
    east.down = 2.0f;
    CHECK(world.actNearest(east, 512.0f));
    CHECK(said(world) == std::vector<std::string>{"Well"});
}

TEST_CASE("World clicks a lever in the plane of a wall, whichever face is first in the map") {
    // The wall of the room beyond, in the lever's plane and facing away.
    for (const bool wallFirst : {true, false}) {
        CAPTURE(wallFirst);
        FakeMaps maps;
        maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
        maps.indoorMap.state.doors.clear();
        auto& faces = maps.indoorMap.geometry.faces;
        mm6r::data::BlvFace wall;
        wall.vertices = {3, 2, 1, 0};
        wall.normal = {-65536, 0, 0};
        faces.insert(wallFirst ? faces.begin() : faces.end(), wall);
        maps.scripts.emplace_back("d01", doorScript());
        World world(maps, kTravel);
        REQUIRE(world.enter("d01.blv", {}).ok());
        const Vec3 west(-1.0f, 0.0f, 0.0f);
        CHECK(world.hint({100.0f, 0.0f, 100.0f}, west, 384.0f) == "Door");
        CHECK(world.act({100.0f, 0.0f, 100.0f}, west, 384.0f));
        CHECK(said(world) == std::vector<std::string>{"It opens"});
        // From the room beyond only its wall is seen, not the lever's back.
        CHECK_FALSE(world.act({-100.0f, 0.0f, 100.0f}, -west, 384.0f));
    }
}

TEST_CASE("World clicks a house's door in the plane of its wall, not one behind the wall") {
    using mm6r::data::EvtOp;
    for (const bool wallFirst : {true, false}) {
        for (const std::int32_t behind : {0, 8}) {
            CAPTURE(wallFirst);
            CAPTURE(behind);
            FakeMaps maps;
            mm6r::data::OdmModel house;
            house.vertices = {{0, -100, 0},      {0, 100, 0},      {0, 100, 200},      {0, -100, 200},
                              {-behind, -40, 0}, {-behind, 40, 0}, {-behind, 40, 150}, {-behind, -40, 150}};
            mm6r::data::OdmFace wall;
            wall.vertices = {0, 1, 2, 3};
            wall.normal = {65536, 0, 0};
            mm6r::data::OdmFace door = wall;
            door.vertices = {4, 5, 6, 7};
            door.attributes = mm6r::data::OdmFace::kClickable;
            door.event = 6;
            house.faces = wallFirst ? std::vector{wall, door} : std::vector{door, wall};
            maps.models = {house};
            std::vector<std::byte> bytes;
            addRecord(bytes, 6, 0, EvtOp::StatusText, {0, 0, 0, 0});
            maps.scripts.emplace_back(
                "oute3",
                mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                      .strings = {"Shop"}});
            World world(maps, kTravel);
            REQUIRE(world.enter("oute3.odm", {}).ok());
            // Straight on and aslant, where the two distances round apart.
            for (const Vec3 eye : {Vec3(200.0f, 0.0f, 50.0f), Vec3(137.0f, 211.0f, 93.0f)}) {
                CHECK(world.act(eye, Vec3(0.0f, 7.0f, 61.0f) - eye, 384.0f) == (behind == 0));
            }
        }
    }
}

TEST_CASE("World: the trigger runs the event of a building's face, clickable or not, as the exe") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    mm6r::data::OdmModel house;
    house.vertices = {{0, -100, 0}, {0, 100, 0}, {0, 100, 200}, {0, -100, 200}};
    mm6r::data::OdmFace wall;
    wall.vertices = {0, 1, 2, 3};
    wall.normal = {65536, 0, 0};
    wall.event = 6; // not clickable
    house.faces = {wall};
    maps.models = {house};
    std::vector<std::byte> bytes;
    addRecord(bytes, 6, 0, EvtOp::StatusText, {0, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {"Water"}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.actNearest({.eye = {200.0f, 0.0f, 100.0f}, .forward = {-1.0f, 0.0f, 0.0f}}, 512.0f));
    CHECK(said(world) == std::vector<std::string>{"Water"});
}

TEST_CASE("World runs the event of a face the party steps onto, once") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    // Two floor tiles at z = 0: x -200..0 plain, x 0..200 a trap (event 4).
    mm6r::data::IndoorMapFiles room;
    for (const auto& v : {std::array<std::int16_t, 3>{-200, -200, 0},
                          {0, -200, 0},
                          {0, 200, 0},
                          {-200, 200, 0},
                          {200, -200, 0},
                          {200, 200, 0}}) {
        mm6r::data::BlvVertex vertex;
        vertex.x = v[0];
        vertex.y = v[1];
        vertex.z = v[2];
        room.geometry.vertices.push_back(vertex);
    }
    mm6r::data::BlvFace plain;
    plain.vertices = {0, 1, 2, 3};
    plain.normal = {0, 0, 65536};
    plain.polygonType = 3;
    mm6r::data::BlvFace trap = plain;
    trap.vertices = {1, 4, 5, 2};
    trap.attributes = mm6r::data::BlvFace::kSteppedOn;
    trap.extra = 1;
    room.geometry.faces = {plain, trap};
    room.geometry.faceExtras.resize(2);
    room.geometry.faceExtras[1].event = 4;
    maps.indoorMap = room;
    std::vector<std::byte> bytes;
    addRecord(bytes, 4, 0, EvtOp::StatusText, {0, 0, 0, 0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {"A trap!"}});
    const auto movement = mm6r::rules::Movement{};
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {.position = {-100.0f, 0.0f, 0.0f}}).ok());

    REQUIRE(world.step({}, movement, 1.0f / 60.0f).ok());
    CHECK(said(world).empty());
    world.placeParty({.position = {100.0f, 0.0f, 0.0f}});
    REQUIRE(world.step({}, movement, 1.0f / 60.0f).ok());
    CHECK(said(world) == std::vector<std::string>{"A trap!"});
    REQUIRE(world.step({}, movement, 1.0f / 60.0f).ok()); // still on it
    CHECK(said(world).empty());
    world.placeParty({.position = {-100.0f, 0.0f, 0.0f}});
    REQUIRE(world.step({}, movement, 1.0f / 60.0f).ok());
    world.placeParty({.position = {100.0f, 0.0f, 0.0f}});
    REQUIRE(world.step({}, movement, 1.0f / 60.0f).ok());
    CHECK(said(world) == std::vector<std::string>{"A trap!"});
    // Over nothing, as in a leap or over the gap between two steps, the party
    // is still on it: coming down on it again runs nothing (the stairs of the
    // Silver Helm Outpost, each of whose steps turns others over).
    world.placeParty({.position = {100.0f, 0.0f, 300.0f}});
    REQUIRE(world.step({}, movement, 1.0f / 60.0f).ok());
    world.placeParty({.position = {100.0f, 0.0f, 0.0f}});
    REQUIRE(world.step({}, movement, 1.0f / 60.0f).ok());
    CHECK(said(world).empty());

    // Arriving on it does not run the event.
    REQUIRE(world.enter("d01.blv", {.position = {100.0f, 0.0f, 0.0f}}).ok());
    REQUIRE(world.step({}, movement, 1.0f / 60.0f).ok());
    CHECK(said(world).empty());
}

TEST_CASE("World stands still while paused, for as long as any reason holds") {
    using mm6r::game::World;
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    const auto movement = mm6r::rules::Movement{};
    World world(maps, kTravel, runningClock());
    REQUIRE(world.enter("d01.blv", {}).ok());
    const auto before = world.clock().ticks();
    const mm6r::game::MotionInput forward{.forward = 1.0f};

    world.setPaused(World::Pause::House, true);
    world.setPaused(World::Pause::Window, true);
    CHECK(world.paused());
    REQUIRE(world.step(forward, movement, 1.0f).ok());
    CHECK(world.clock().ticks() == before);                   // no time passes
    CHECK(world.party().position.x == doctest::Approx(0.0f)); // nor does the party move
    world.setPaused(World::Pause::House, false);
    CHECK(world.paused()); // the window still holds it
    REQUIRE(world.step(forward, movement, 1.0f).ok());
    CHECK(world.clock().ticks() == before);

    world.setPaused(World::Pause::Window, false);
    CHECK_FALSE(world.paused());
    REQUIRE(world.step({}, movement, 1.0f).ok());
    CHECK(world.clock().ticks() > before);
    // Waiting passes time even while paused.
    world.setPaused(World::Pause::House, true);
    const auto waited = world.clock().ticks();
    world.wait(60);
    CHECK(world.clock().ticks() > waited);
}

TEST_CASE("World lets the party into an open house and names the hours of a closed one") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
    // House 42, open 6 to 18; GLOBAL.TXT with the strings a closed house uses.
    maps.houseTable = mm6r::data::HouseTable::parse(
        mm6r::data::TabTable::parse(
            "42\t42\tGeneral Store\tE3\t12\tSupply\tGloria\tShopkeeper\t0\t0\t0\t0\t1\t-"
            "\t-\t-\t\t\t6\t18\r\n",
            "2DEvents.txt")
            .value());
    maps.globalText = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("414\tThis place is open from %d%s to %d%s\r\n472\tam\r\n473\tpm\r\n",
                                    "GLOBAL.TXT")
            .value());
    std::vector<std::byte> bytes;
    addRecord(bytes, 5, 0, EvtOp::Hint, {42});
    addRecord(bytes, 5, 0, EvtOp::SpeakInHouse, {42, 0, 0, 0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());

    const Vec3 eye(100.0f, 0.0f, 100.0f);
    const Vec3 west(-1.0f, 0.0f, 0.0f);
    CHECK(world.hint(eye, west, 384.0f) == "Supply"); // the house's name, not string 42
    CHECK(world.pointed(eye, west, 384.0f).house.has_value());
    world.clock().setTime(0, 22.0f);
    CHECK(world.act(eye, west, 384.0f));
    CHECK(world.house() == nullptr);
    CHECK(said(world) == std::vector<std::string>{"This place is open from 6am to 6pm"});

    world.clock().setTime(1, 9.0f);
    world.setPortalTowns({{"oute3.odm", 15}, {"D01.blv", 3}});
    CHECK(world.roster().lastTown == 0);
    CHECK(world.act(eye, west, 384.0f));
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->name == "Supply");
    CHECK(world.roster().lastTown == 3); // a house entered in a town of Town Portal
    world.leaveHouse();
    CHECK(world.house() == nullptr);
}

TEST_CASE("World gives barrels their contents and runs global.evt for them") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    FakeMaps maps;
    // Three barrels to the east, north and west of the party; two slots, so
    // the third, last in the map's order, holds nothing.
    const auto barrelAt = [](std::int32_t x, std::int32_t y) {
        mm6r::data::BlvDecoration barrel;
        barrel.name = "barrel";
        barrel.position = {x, y, 0};
        return barrel;
    };
    maps.outdoorDecorations = {barrelAt(400, 0), barrelAt(0, 400), barrelAt(-400, 0)};
    const auto kinds = mm6r::data::DecorationList::parse(mm6r::test::decorationList(
        {{.name = "well", .height = 100, .radius = 60}, {.name = "barrel", .height = 40, .radius = 30}}));
    REQUIRE(kinds.ok());
    maps.decorationKinds = kinds.value();
    maps.topicTable = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("410\tEmpty Barrel\r\n411\tBarrel of Red liquid\r\n", "npctopic.txt")
            .value());
    std::vector<std::byte> talk;
    addRecord(talk, 410, 0, EvtOp::StatusText, {0, 0, 0, 0});
    addRecord(talk, 411, 0, EvtOp::StatusText, {1, 0, 0, 0});
    addRecord(talk, 411, 1, EvtOp::Add, {static_cast<int>(EvtVariable::MightBase), 1, 0, 0, 0});
    addRecord(talk, 411, 2, EvtOp::Add, {static_cast<int>(EvtVariable::ColdResistanceBase), 2, 0, 0, 0});
    addRecord(talk, 411, 3, EvtOp::ChangeEvent, {0x9a, 0x01, 0, 0});
    maps.talkScript = {.events = mm6r::data::EvtScript::parse(talk, "global.evt").value(),
                       .strings = {"The barrel is empty", "+1 Might permanent"}};
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    mm6r::rules::DecorationContents contents{.firstEvent = 400, .firstVariable = 75, .slots = 2, .kinds = {}};
    contents.kinds.push_back({.decorations = {1}, .contents = {{.below = 100, .value = 11, .spread = 0}}});
    world.setDecorationContents(contents);
    world.select(1);

    const Vec3 eye(0.0f, 0.0f, 20.0f);
    CHECK(world.decorationEvent(0) == 411u);
    CHECK(world.decorationEvent(1) == 411u);
    CHECK_FALSE(world.decorationEvent(2).has_value());
    const auto pointed = world.pointed(eye, {1.0f, 0.0f, 0.0f}, 384.0f);
    CHECK(pointed.hint == "Barrel of Red liquid");
    CHECK(pointed.content == 411u);
    CHECK_FALSE(world.hint(eye, {-1.0f, 0.0f, 0.0f}, 384.0f).has_value());

    // Drunk: the selected character's base Might and cold resistance up, the barrel empty.
    const int might = world.roster().characters[1].statistics[0];
    CHECK(world.act(eye, {1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(said(world) == std::vector<std::string>{"+1 Might permanent"});
    CHECK(world.roster().characters[1].statistics[0] == might + 1);
    CHECK(world.roster().characters[1].resistances[1] == 2);
    CHECK(world.roster().characters[0].statistics[0] == world.roster().characters[2].statistics[0]);
    CHECK(world.decorationEvent(0) == 410u);
    CHECK(world.hint(eye, {1.0f, 0.0f, 0.0f}, 384.0f) == "Empty Barrel");
    CHECK(world.act(eye, {1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(said(world) == std::vector<std::string>{"The barrel is empty"});
    // The other barrel is still full.
    CHECK(world.decorationEvent(1) == 411u);

    // Clicked by its sprite: within reach while its depth less its radius
    // is short of it (read from the exe); one holding nothing takes the click
    // and does nothing.
    CHECK_FALSE(world.actOnDecoration(1, 542.0f, 512.0f));
    CHECK(said(world).empty());
    CHECK(world.actOnDecoration(1, 541.0f, 512.0f));
    CHECK(said(world) == std::vector<std::string>{"+1 Might permanent"});
    CHECK(world.actOnDecoration(2, 10.0f, 512.0f));
    CHECK(said(world).empty());
}

TEST_CASE("World gives a decoration another kind, or hides it, as SetSprite says; its hint is its event's") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    // A food tree with event 5, as the apple trees of New Sorpigal.
    mm6r::data::BlvDecoration tree;
    tree.name = "tree06a";
    tree.position = {400, 0, 0};
    tree.unknown14[1] = 5;
    maps.outdoorDecorations = {tree};
    const auto kinds = mm6r::data::DecorationList::parse(mm6r::test::decorationList(
        {{.name = "tree06", .height = 300, .radius = 60}, {.name = "tree06a", .height = 300, .radius = 60}}));
    REQUIRE(kinds.ok());
    maps.decorationKinds = kinds.value();
    // Event 5: hint "Tree"; the first click picks the apple and the tree
    // takes the kind tree06; event 6 hides it and keeps its kind.
    const auto sprite = [](std::initializer_list<int> head, std::string_view name) {
        std::vector<int> args(head);
        for (const char c : name) {
            args.push_back(static_cast<unsigned char>(c));
        }
        args.push_back(0);
        return args;
    };
    std::vector<std::byte> bytes;
    const auto add = [&bytes](std::uint16_t event, std::uint8_t step, EvtOp op,
                              const std::vector<int>& args) {
        bytes.push_back(static_cast<std::byte>(4 + args.size()));
        bytes.push_back(static_cast<std::byte>(event & 0xFFU));
        bytes.push_back(static_cast<std::byte>(event >> 8U));
        bytes.push_back(static_cast<std::byte>(step));
        bytes.push_back(static_cast<std::byte>(op));
        for (const int value : args) {
            bytes.push_back(static_cast<std::byte>(value));
        }
    };
    add(5, 0, EvtOp::Hint, {0});
    add(5, 0, EvtOp::SetSprite, sprite({0, 0, 0, 0, 1}, "Tree06"));
    add(6, 0, EvtOp::SetSprite, sprite({0, 0, 0, 0, 0}, "0"));
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {"Tree"}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.decorationHint(0) == "Tree");
    CHECK(world.decorationKinds().empty());
    const auto changes = world.decorationChanges();
    world.runEvent(5);
    REQUIRE(world.decorationKinds().contains(0));
    CHECK(world.decorationKinds().at(0) == "Tree06");
    CHECK(world.decorationChanges() != changes);
    CHECK_FALSE(world.goneDecorations().contains(0));
    const auto columns = world.collider().cylinderCount();
    world.runEvent(6);
    CHECK(world.goneDecorations().contains(0));
    CHECK(world.collider().cylinderCount() == columns - 1); // hidden, nor met when walked into
    CHECK(world.decorationKinds().at(0) == "Tree06");       // "0" keeps the kind
    // A map loaded anew starts as the map has it.
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.decorationKinds().empty());
}

TEST_CASE("World ends an event that takes more gold than the party has, taking none") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    FakeMaps maps;
    std::vector<std::byte> bytes;
    // Event 20: take 50 gold, then say "Paid".
    addRecord(bytes, 20, 0, EvtOp::Subtract, {static_cast<int>(EvtVariable::Gold), 50, 0, 0, 0});
    addRecord(bytes, 20, 1, EvtOp::StatusText, {0, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {"Paid"}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.roster().gold = 10;
    world.runEvent(20);
    CHECK(world.roster().gold == 10);
    CHECK(said(world).empty());
    world.roster().gold = 100;
    world.runEvent(20);
    CHECK(world.roster().gold == 50);
    CHECK(said(world) == std::vector<std::string>{"Paid"});
}

TEST_CASE("World adds and takes the food events name, saying what was found as the exe does") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    FakeMaps maps;
    maps.globalText = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("502\tYou find %lu food\r\n504\tYou lose %lu food\r\n", "GLOBAL.TXT")
            .value());
    std::vector<std::byte> bytes;
    addRecord(bytes, 20, 0, EvtOp::Add, {static_cast<int>(EvtVariable::Food), 2, 0, 0, 0});
    addRecord(bytes, 21, 0, EvtOp::Add, {static_cast<int>(EvtVariable::RandomFood), 3, 0, 0, 0});
    addRecord(bytes, 22, 0, EvtOp::Subtract, {static_cast<int>(EvtVariable::Food), 50, 0, 0, 0});
    addRecord(bytes, 23, 0, EvtOp::Compare, {static_cast<int>(EvtVariable::Food), 1, 0, 0, 0, 2});
    addRecord(bytes, 23, 1, EvtOp::Exit, {0});
    addRecord(bytes, 23, 2, EvtOp::Set, {static_cast<int>(EvtVariable::Food), 9, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.roster().food = 7;
    world.runEvent(20);
    CHECK(world.roster().food == 9);
    CHECK(said(world) == std::vector<std::string>{"You find 2 food"});
    world.runEvent(21);
    CHECK(world.roster().food >= 10);
    CHECK(world.roster().food <= 12);
    CHECK(said(world).size() == 1);
    world.runEvent(22);
    CHECK(world.roster().food == 0);
    world.runEvent(23); // none: not set
    CHECK(world.roster().food == 0);
    world.roster().food = 1;
    world.runEvent(23);
    CHECK(world.roster().food == 9);
}

TEST_CASE("World hurts the characters DamagePlayer names through what the game makes of the kind") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    std::vector<std::byte> bytes;
    // Event 21: 30 of poison (kind 5) to all (5).
    addRecord(bytes, 21, 0, EvtOp::DamagePlayer, {5, 5, 30, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    std::vector<std::pair<int, int>> hurts;
    world.setCharacterEvents([&hurts](const mm6r::rules::Character&) {
        return mm6r::game::CharacterEventContext{
            .fullHitPoints = 0,
            .fullSpellPoints = 0,
            .now = 0,
            .hurt = {},
            .damage = [&hurts](mm6r::rules::Character&, int kind,
                               int amount) { hurts.emplace_back(kind, amount); },
            .year = 0};
    });
    world.runEvent(21);
    CHECK(hurts.size() == world.roster().characters.size());
    CHECK(hurts.front() == std::pair(5, 30));
}

TEST_CASE(
    "World: Compare of an item looks in the bags of those ForPlayer names and in the hand, taking none") {
    // The Stone Face of the Hall of the Fire Lord: each character without
    // the item is hurt (found in the exe: 0x4401a9 looks through the 138
    // items of the character Compare is for, then at the item in the hand).
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    constexpr auto kItems = static_cast<int>(EvtVariable::Inventory);
    FakeMaps maps;
    std::vector<std::byte> bytes;
    for (std::uint8_t who = 0; who < 4; ++who) {
        const auto at = static_cast<std::uint8_t>(who * 3);
        addRecord(bytes, 21, at, EvtOp::ForPlayer, {who});
        addRecord(bytes, 21, static_cast<std::uint8_t>(at + 1), EvtOp::Compare,
                  {kItems, 0xE2, 0x01, 0, 0, static_cast<std::uint8_t>(at + 3)});
        addRecord(bytes, 21, static_cast<std::uint8_t>(at + 2), EvtOp::DamagePlayer, {who, 0, 50, 0, 0, 0});
    }
    addRecord(bytes, 21, 12, EvtOp::Exit, {0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    REQUIRE(world.roster().characters.size() == 4);
    std::vector<const mm6r::rules::Character*> hurt;
    world.setCharacterEvents([&hurt](const mm6r::rules::Character&) {
        return mm6r::game::CharacterEventContext{
            .fullHitPoints = 0,
            .fullSpellPoints = 0,
            .now = 0,
            .hurt = {},
            .damage = [&hurt](mm6r::rules::Character& character, int, int) { hurt.push_back(&character); },
            .year = 0};
    });
    auto& characters = world.roster().characters;
    characters[0].items = {{.number = 482}};
    characters[2].items = {{.number = 482}};
    world.runEvent(21);
    REQUIRE(hurt.size() == 2);
    CHECK(hurt[0] == &characters[1]);
    CHECK(hurt[1] == &characters[3]);
    CHECK(characters[0].items.size() == 1); // not taken
    // The one in the hand passes for whoever is asked.
    hurt.clear();
    world.held() = mm6r::rules::CharacterItem{.number = 482};
    world.runEvent(21);
    CHECK(hurt.empty());
}

TEST_CASE("World takes away a decoration whose event becomes none") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    mm6r::data::BlvDecoration sack;
    sack.name = "sack";
    sack.position = {400, 0, 0};
    maps.outdoorDecorations = {sack};
    const auto kinds = mm6r::data::DecorationList::parse(
        mm6r::test::decorationList({{.name = "sack", .height = 40, .radius = 30}}));
    REQUIRE(kinds.ok());
    maps.decorationKinds = kinds.value();
    std::vector<std::byte> talk;
    addRecord(talk, 429, 0, EvtOp::StatusText, {0, 0, 0, 0});
    addRecord(talk, 429, 1, EvtOp::ChangeEvent, {0, 0, 0, 0});
    maps.talkScript = {.events = mm6r::data::EvtScript::parse(talk, "global.evt").value(),
                       .strings = {"Empty sack"}};
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    mm6r::rules::DecorationContents contents{
        .firstEvent = 400, .firstVariable = 75, .slots = 124, .kinds = {}};
    contents.kinds.push_back({.decorations = {0}, .contents = {{.below = 100, .value = 29, .spread = 0}}});
    world.setDecorationContents(contents);
    const auto changes = world.decorationChanges();
    const auto columns = world.collider().cylinderCount();
    CHECK(world.act({0.0f, 0.0f, 20.0f}, {1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(world.goneDecorations() == std::set<std::size_t>{0});
    CHECK(world.collider().cylinderCount() == columns - 1); // nor met when walked into
    CHECK(world.decorationChanges() != changes);
    CHECK_FALSE(world.decorationEvent(0).has_value());
    CHECK_FALSE(world.act({0.0f, 0.0f, 20.0f}, {1.0f, 0.0f, 0.0f}, 384.0f));
}

TEST_CASE("World keeps each map's event variables, and changes the characters ForPlayer names") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    FakeMaps maps;
    mm6r::data::OdmModel house;
    house.vertices = {{0, -100, 0}, {0, 100, 0}, {0, 100, 200}, {0, -100, 200}};
    mm6r::data::OdmFace wall;
    wall.vertices = {0, 1, 2, 3};
    wall.normal = {65536, 0, 0};
    wall.attributes = mm6r::data::OdmFace::kClickable;
    wall.event = 6;
    house.faces = {wall};
    maps.models = {house};
    // Event 6: the first of the map's variables up by one; everyone's
    // temporary Might set to 10; the second character's severe poison begun.
    const auto first = static_cast<int>(EvtVariable::FirstMapVariable);
    std::vector<std::byte> bytes;
    addRecord(bytes, 6, 0, EvtOp::Add, {first, 1, 0, 0, 0});
    addRecord(bytes, 6, 1, EvtOp::ForPlayer, {5});
    addRecord(bytes, 6, 2, EvtOp::Set, {static_cast<int>(EvtVariable::MightBonus), 10, 0, 0, 0});
    addRecord(bytes, 6, 3, EvtOp::ForPlayer, {1});
    addRecord(bytes, 6, 4, EvtOp::Set, {static_cast<int>(EvtVariable::FirstCondition) + 10, 0, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.clock().setTicks(1000); // a condition begins at a time, 0 being none
    const Vec3 eye(200.0f, 0.0f, 50.0f);
    REQUIRE(world.act(eye, {-1.0f, 0.0f, 0.0f}, 384.0f));
    REQUIRE(world.act(eye, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(world.mapVariables()[0] == 2);
    for (const auto& character : world.roster().characters) {
        CHECK(character.statisticBonuses[0] == 10);
    }
    CHECK(world.roster().characters[1].conditions[10] != 0);
    CHECK(world.roster().characters[0].conditions[10] == 0);
    // Away and back: the map's variables as they were left.
    REQUIRE(world.enter("outd3.odm", {}).ok());
    CHECK(world.mapVariables()[0] == 0);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.mapVariables()[0] == 2);

    // Made anew once its refill days have passed since it last was.
    world.setRefillDays(
        [](std::string_view file) { return file == "oute3.odm" ? std::optional(7) : std::nullopt; });
    REQUIRE(world.enter("outd3.odm", {}).ok());
    world.wait(mm6r::game::GameClock::kMinutesPerDay * 6);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.mapVariables()[0] == 2); // six days: kept
    REQUIRE(world.enter("outd3.odm", {}).ok());
    world.wait(mm6r::game::GameClock::kMinutesPerDay);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.mapVariables()[0] == 0); // seven: new
}

TEST_CASE("World makes the monsters of the spawn points when a map is made anew, and keeps them") {
    FakeMaps maps;
    // Index 1: the first monster of the map, two to two; index 7: one of the
    // first monster's second variant; kind 2 of an item and index 13 none.
    maps.outdoorSpawns = {{.position = {1000, 2000, 0}, .radius = 0, .kind = 1, .index = 1, .attributes = 0},
                          {.position = {-3000, 0, 0}, .radius = 0, .kind = 2, .index = 7, .attributes = 0},
                          {.position = {0, 0, 0}, .radius = 0, .kind = 0, .index = 1, .attributes = 0},
                          {.position = {0, 0, 0}, .radius = 0, .kind = 3, .index = 13, .attributes = 0}};
    const auto list = mm6r::data::MonsterList::parse(
        mm6r::test::monsterList({{.name = "impa", .standing = ""}, {.name = "ImpB", .standing = ""}}));
    REQUIRE(list.ok());
    const auto table = mm6r::data::TabTable::parse("1\tImpA\tLittle Imp\t1\t11\r\n"
                                                   "2\tImpB\tBig Imp\t2\t22\r\n",
                                                   "MONSTERS.TXT");
    REQUIRE(table.ok());
    const auto kinds = mm6r::data::MonsterTable::parse(table.value());
    mm6r::data::MapStats::Map row;
    row.monsters[0] = {.percent = 100, .picture = "Imp", .difficulty = 1, .least = 2, .most = 2};
    const auto rules = mm6r::rules::parseSpawnRules(R"({"spawn": {"fixedFrom": 4, "letters": "ABC",
        "variants": [[100, 0]], "ringIndoors": 64, "ringOutdoors": 128, "angleUnits": 2048,
        "floorReach": 1024, "most": 500}})",
                                                    "test");
    REQUIRE(rules.ok());
    World world(maps, kTravel);
    world.setMonsterSpawn(
        {.rules = rules.value(),
         .mapOf = [&row](std::string_view file) { return file == "oute3.odm" ? &row : nullptr; },
         .kinds = &kinds,
         .list = &list.value(),
         .sectorOf = {}});
    REQUIRE(world.enter("oute3.odm", {}).ok());
    const auto monsters = world.monsters();
    REQUIRE(monsters.size() == 3);
    CHECK(monsters[0].name == "Little Imp");
    CHECK(monsters[0].kind == 1);
    CHECK(monsters[0].hitPoints == 11);
    CHECK(monsters[0].position == std::array<std::int16_t, 3>{1000, 2000, 0});
    CHECK(monsters[0].startPosition == monsters[0].position);
    // The second on the ring around the point.
    const float away = std::hypot(static_cast<float>(monsters[1].position[0] - 1000),
                                  static_cast<float>(monsters[1].position[1] - 2000));
    CHECK(away == doctest::Approx(128.0f).epsilon(0.02));
    CHECK(monsters[2].name == "Big Imp");
    CHECK(monsters[2].kind == 2);
    CHECK(monsters[2].position == std::array<std::int16_t, 3>{-3000, 0, 0});

    // Away and back: the same monsters; made anew, new ones.
    const auto first = std::vector(monsters.begin(), monsters.end());
    REQUIRE(world.enter("outd3.odm", {}).ok());
    CHECK(world.monsters().empty());
    REQUIRE(world.enter("oute3.odm", {}).ok());
    REQUIRE(world.monsters().size() == 3);
    CHECK(world.monsters()[1].position == first[1].position);
    world.setRefillDays([](std::string_view) { return std::optional(1); });
    REQUIRE(world.enter("outd3.odm", {}).ok());
    world.wait(mm6r::game::GameClock::kMinutesPerDay);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.monsters().size() == 3);

    // A map of a save the party has been on: its own monsters and variables,
    // no more are made till its refill days have passed since the save's day.
    maps.savedLand.header.at(0) = std::byte{1};
    maps.savedLand.header.at(4) = std::byte{5};
    maps.savedLand.eventVariables.at(3) = std::byte{7};
    maps.savedLand.monsters.assign(1, first.front());
    World again(maps, kTravel);
    again.setMonsterSpawn(
        {.rules = rules.value(),
         .mapOf = [&row](std::string_view file) { return file == "oute3.odm" ? &row : nullptr; },
         .kinds = &kinds,
         .list = &list.value(),
         .sectorOf = {}});
    again.setRefillDays([](std::string_view) { return std::optional(7); });
    again.wait(mm6r::game::GameClock::kMinutesPerDay * 5); // the sixth day
    REQUIRE(again.enter("oute3.odm", {}).ok());
    CHECK(again.monsters().size() == 1);
    CHECK(again.mapVariables()[3] == 7);
    REQUIRE(again.enter("outd3.odm", {}).ok());
    again.wait(mm6r::game::GameClock::kMinutesPerDay * 6); // the twelfth
    REQUIRE(again.enter("oute3.odm", {}).ok());
    CHECK(again.monsters().size() == 3);
    CHECK(again.mapVariables()[3] == 0);
}

TEST_CASE("World tells what a fountain did once its note is known") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    FakeMaps maps;
    mm6r::data::OdmModel house;
    house.vertices = {{0, -100, 0}, {0, 100, 0}, {0, 100, 200}, {0, -100, 200}};
    mm6r::data::OdmFace wall;
    wall.vertices = {0, 1, 2, 3};
    wall.normal = {65536, 0, 0};
    wall.attributes = mm6r::data::OdmFace::kClickable;
    wall.event = 6;
    house.faces = {wall};
    maps.models = {house};
    // Event 6, as New Sorpigal's well of luck: its hint, "Refreshing!",
    // what it did, its note.
    const auto notes = static_cast<int>(EvtVariable::Autonotes);
    std::vector<std::byte> bytes;
    addRecord(bytes, 6, 0, EvtOp::Hint, {0});
    addRecord(bytes, 6, 0, EvtOp::StatusText, {1, 0, 0, 0});
    addRecord(bytes, 6, 1, EvtOp::StatusText, {2, 0, 0, 0});
    addRecord(bytes, 6, 2, EvtOp::Set, {notes, 30, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {"Well", "Refreshing!", "+2 Luck permanent"}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    const Vec3 eye(200.0f, 0.0f, 50.0f);
    const auto pointed = world.pointed(eye, {-1.0f, 0.0f, 0.0f}, 384.0f);
    CHECK(pointed.event == std::uint16_t{6});
    CHECK(world.knownEffect(6).empty());
    REQUIRE(world.act(eye, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(world.knownEffect(6) == "+2 Luck permanent");
    CHECK(world.knownEffect(7).empty());
}

TEST_CASE("World knows who is in the house and talks about their topics") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
    maps.houseTable = mm6r::data::HouseTable::parse(
        mm6r::data::TabTable::parse("92\t92\tHouse R1\tE3\t1\tHome\tAndover\tPeasant\r\n", "2DEvents.txt")
            .value());
    maps.npcTable = mm6r::data::NpcTable::parse(
        mm6r::data::TabTable::parse("1\tAndover\t81\t0\t0\t0\t92\t74\t0\t0\t1\t0\t0\r\n"
                                    "2\tMaria\t126\t0\t0\t0\t93\t48\t0\t1\t8\t0\t0\r\n",
                                    "NPCdata.txt")
            .value());
    maps.topicTable = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("1\tThe Letter\r\n", "npctopic.txt").value());
    std::vector<std::byte> talk;
    addRecord(talk, 1, 0, EvtOp::ShowMessage, {3, 0, 0, 0});
    maps.talkScript = {.events = mm6r::data::EvtScript::parse(talk, "global.evt").value(),
                       .strings = {"", "", "", "Oh! The Seal."}};
    std::vector<std::byte> door;
    addRecord(door, 5, 0, EvtOp::SpeakInHouse, {92, 0, 0, 0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(door, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(world.people().empty());
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));

    const auto people = world.people();
    REQUIRE(people.size() == 1);
    CHECK(people[0]->name == "Andover");
    CHECK(world.topic(people[0]->events[0]) == "The Letter");
    world.talk(people[0]->events[0]);
    CHECK(said(world) == std::vector<std::string>{"Oh! The Seal."});
}

TEST_CASE("World: a person of a house with news tells one, of map 1's where the map has none, kept") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
    maps.houseTable = mm6r::data::HouseTable::parse(
        mm6r::data::TabTable::parse("92\t92\tHouse R1\tE3\t1\tHome\tAndover\tPeasant\r\n", "2DEvents.txt")
            .value());
    maps.npcTable = mm6r::data::NpcTable::parse(
        mm6r::data::TabTable::parse("1\tAndover\t81\t0\t0\t0\t92\t74\t0\t0\t0\t0\t0\r\n"
                                    "2\tDini\t392\t0\t0\t0\t92\t77\t0\t1\t0\t0\t0\r\n",
                                    "NPCdata.txt")
            .value());
    maps.streetTables.news = mm6r::data::NpcNews::parse(
        mm6r::data::TabTable::parse("Regional News\r\n#\tMap\tTopic\tNews Text\r\n"
                                    "1\t2\tElsewhere\tFar away.\r\n"
                                    "2\t1\tFountains\tThe fountains are magical.\r\n",
                                    "NPCNews.txt")
            .value());
    std::vector<std::byte> door;
    addRecord(door, 5, 0, EvtOp::SpeakInHouse, {92, 0, 0, 0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(door, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    const auto& andover = maps.npcTable.npcs()[0];
    const auto& dini = maps.npcTable.npcs()[1];
    CHECK_FALSE(world.newsOf(dini).has_value()); // not met yet
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK_FALSE(world.newsOf(andover).has_value());
    REQUIRE(world.newsOf(dini).has_value());
    CHECK(maps.streetTables.news.items()[*world.newsOf(dini)].topic == "Fountains");
}

TEST_CASE("World: an event's quest bit changed shows the sparks of its change over the face") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    constexpr auto kBits = static_cast<int>(EvtVariable::QuestBits);
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    std::vector<std::byte> map;
    addRecord(map, 5, 0, EvtOp::Set, {kBits, 30, 0, 0, 0});
    addRecord(map, 6, 0, EvtOp::Subtract, {kBits, 30, 0, 0, 0});
    addRecord(map, 7, 0, EvtOp::ForPlayer, {5});
    addRecord(map, 7, 1, EvtOp::Add, {kBits, 31, 0, 0, 0});
    maps.scripts.emplace_back(
        "d01",
        mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(map, "d01.evt").value(), .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    world.setEventSparks({{kBits, {.set = "over01", .add = "over02", .subtract = {}}}});
    using Sparks = std::vector<std::pair<std::size_t, std::string>>;
    world.select(2);
    world.runEvent(5);
    CHECK(world.takeSparks() == Sparks{{2, "over01"}}); // the selected character
    world.runEvent(6);
    CHECK(world.takeSparks().empty()); // none for this change
    world.runEvent(7);
    const auto added = world.takeSparks();
    REQUIRE(added.size() == 4); // all four
    CHECK(added.front().second == "over02");
}

TEST_CASE("World keeps the quest bits, items, gold and topics events change") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    constexpr auto kBits = static_cast<int>(EvtVariable::QuestBits);
    constexpr auto kItems = static_cast<int>(EvtVariable::Inventory);
    constexpr auto kGold = static_cast<int>(EvtVariable::Gold);
    constexpr auto kNotes = static_cast<int>(EvtVariable::Autonotes);
    FakeMaps maps;
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
    mm6r::data::DlvChest chest;
    chest.items[0] = std::byte{43}; // the code
    maps.indoorMap.state.chests = {chest};
    maps.houseTable = mm6r::data::HouseTable::parse(
        mm6r::data::TabTable::parse("89\t1\tTown Hall\tE3\t14\tTown Hall\tJanice\tClerk\r\n", "2DEvents.txt")
            .value());
    maps.npcTable = mm6r::data::NpcTable::parse(
        mm6r::data::TabTable::parse("7\tJanice\t537\t0\t0\t0\t89\t72\t0\t0\t3\t0\t9\r\n"
                                    "8\tMaria\t126\t0\t0\t0\t93\t48\t0\t1\t8\t0\t0\r\n",
                                    "NPCdata.txt")
            .value());
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("42\tkeys3\tKey\t0\r\n43\tscroll5\tCode\t0\r\n", "ITEMS.TXT").value());
    maps.globalText = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("471\tYou found an item (%s)!\r\n", "GLOBAL.TXT").value());

    // Topic 3 gives the quest and its key; topic 4 pays for the code, once.
    std::vector<std::byte> talk;
    addRecord(talk, 3, 0, EvtOp::Set, {kBits, 83, 0, 0, 0});
    addRecord(talk, 3, 1, EvtOp::Add, {kItems, 42, 0, 0, 0});
    addRecord(talk, 3, 2, EvtOp::SetNpcTopic, {7, 0, 0, 0, 0, 4, 0, 0, 0});
    addRecord(talk, 4, 0, EvtOp::ForPlayer, {5});
    addRecord(talk, 4, 1, EvtOp::Compare, {kItems, 43, 0, 0, 0, 4});
    addRecord(talk, 4, 2, EvtOp::ShowMessage, {1, 0, 0, 0});
    addRecord(talk, 4, 3, EvtOp::Exit, {0});
    addRecord(talk, 4, 4, EvtOp::ShowMessage, {2, 0, 0, 0});
    addRecord(talk, 4, 5, EvtOp::Subtract, {kItems, 43, 0, 0, 0});
    addRecord(talk, 4, 6, EvtOp::Add, {kGold, 0xD0, 0x07, 0, 0}); // 2000
    addRecord(talk, 4, 7, EvtOp::Subtract, {kBits, 83, 0, 0, 0});
    addRecord(talk, 4, 8, EvtOp::Set, {kNotes, 4, 0, 0, 0});
    addRecord(talk, 4, 9, EvtOp::SetNpcTopic, {7, 0, 0, 0, 0, 5, 0, 0, 0});
    addRecord(talk, 4, 10, EvtOp::MoveNpc, {8, 0, 0, 0, 89, 0, 0, 0});
    maps.talkScript = {.events = mm6r::data::EvtScript::parse(talk, "global.evt").value(),
                       .strings = {"", "Get going!", "Here's your gold!"}};

    // The door of the hall; a locked door the key opens; the chest; a well
    // that pays what is above 100 gold.
    std::vector<std::byte> map;
    addRecord(map, 5, 0, EvtOp::SpeakInHouse, {89, 0, 0, 0});
    addRecord(map, 6, 0, EvtOp::Compare, {kBits, 0x2C, 0x01, 0, 0, 4}); // 300
    addRecord(map, 6, 1, EvtOp::Compare, {kItems, 42, 0, 0, 0, 3});
    addRecord(map, 6, 2, EvtOp::Exit, {0});
    addRecord(map, 6, 3, EvtOp::Subtract, {kItems, 42, 0, 0, 0});
    addRecord(map, 6, 4, EvtOp::Set, {kBits, 0x2C, 0x01, 0, 0});
    addRecord(map, 7, 0, EvtOp::OpenChest, {0});
    addRecord(map, 8, 0, EvtOp::Compare, {kGold, 0xE8, 0x07, 0, 0, 2}); // 2024
    addRecord(map, 8, 1, EvtOp::Exit, {0});
    addRecord(map, 8, 2, EvtOp::StatusText, {0, 0, 0, 0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(map, "d01.evt").value(),
                                     .strings = {"Rich!"}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    const auto bag = [&world] { return bagNumbers(world); };

    // The door stays locked without the key.
    world.runEvent(6);
    CHECK_FALSE(world.hasQuestBit(300));

    world.runEvent(5);
    REQUIRE(world.people().size() == 1);
    const auto& janice = *world.people()[0];
    CHECK(world.topicsOf(janice) == std::array<std::uint32_t, 3>{3, 0, 9});
    world.talk(3);
    CHECK(world.hasQuestBit(83));
    CHECK(bag() == std::vector<std::int32_t>{42});
    CHECK(world.held().has_value()); // into the hand
    CHECK(said(world).empty());      // given, not found
    CHECK(world.topicsOf(janice) == std::array<std::uint32_t, 3>{4, 0, 9});
    // Without the code she sends the party off.
    world.talk(4);
    CHECK(said(world) == std::vector<std::string>{"Get going!"});
    world.leaveHouse();

    // The key opens the door, and is kept by it; the door stays open.
    world.runEvent(6);
    CHECK(world.hasQuestBit(300));
    CHECK(bag().empty());
    world.runEvent(6);
    CHECK(world.hasQuestBit(300));

    world.runEvent(7);
    takeAll(world);
    CHECK(bag() == std::vector<std::int32_t>{43});
    (void)world.takeMessages();

    world.runEvent(5);
    world.talk(4);
    CHECK(said(world) == std::vector<std::string>{"Here's your gold!"});
    CHECK(bag().empty());
    CHECK(world.gold() == 2000);
    CHECK_FALSE(world.hasQuestBit(83));
    CHECK(world.hasAutonote(4));
    CHECK_FALSE(world.hasAutonote(5));
    CHECK(world.topicsOf(janice) == std::array<std::uint32_t, 3>{5, 0, 9});
    // A topic taken off by the game itself (a guild joined), as SetNpcTopic does.
    world.setTopic(janice.number, 2, 0);
    CHECK(world.topicsOf(janice) == std::array<std::uint32_t, 3>{5, 0, 0});
    world.setTopic(janice.number, 3, 7); // no fourth slot
    CHECK(world.topicsOf(janice) == std::array<std::uint32_t, 3>{5, 0, 0});
    // Maria moved into the hall.
    const auto people = world.people();
    REQUIRE(people.size() == 2);
    CHECK(people[1]->name == "Maria");
    world.leaveHouse();

    // Gold is compared as at least the value.
    world.runEvent(8);
    CHECK(said(world).empty());
}

TEST_CASE("game: the Goblinwatch quest of New Sorpigal is taken and turned in" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enterAtStart("OutE3.Odm").ok());
    const auto bag = [&world] { return bagNumbers(world); };
    // The Town Hall of New Sorpigal: its clerk gives the quest and the key.
    const auto* janice = [&]() -> const mm6r::data::Npc* {
        for (const auto& npc : maps.value().npcs().npcs()) {
            if (npc.house == 89 && npc.events[0] == 3) {
                return &npc;
            }
        }
        return nullptr;
    }();
    REQUIRE(janice != nullptr);
    world.talk(world.topicsOf(*janice)[0]);
    const auto key = bag();
    REQUIRE(key.size() == 1);
    CHECK(world.topicsOf(*janice)[0] == 4);
    (void)world.takeMessages();
    // Without the code she sends the party off.
    world.talk(4);
    CHECK(world.gold() == 0);
    CHECK(said(world).size() == 1);

    // Goblinwatch opens with the key, which stays in its door; its entrance shows first,
    // its picture a staircase down (dialog 5).
    world.runEvent(101);
    REQUIRE(world.atEntrance());
    CHECK(world.passageDialog() == 5);
    CHECK(world.house()->name == "Goblinwatch");
    REQUIRE(world.goThrough().ok());
    CHECK(world.mapFile() == "d01.blv");
    CHECK(bag().empty());
    // Its first chest holds the code, first, and random items made as it opens.
    world.runEvent(41);
    takeAll(world);
    const auto code = bag();
    REQUIRE_FALSE(code.empty());
    CHECK(maps.value().items().find(code[0]) != nullptr);
    for (const auto item : code) {
        CHECK(maps.value().items().find(item) != nullptr);
    }
    (void)world.takeMessages();

    world.talk(4);
    CHECK(world.gold() == 2000);
    CHECK(bag() == code); // her event does not take the code
    CHECK(world.topicsOf(*janice)[0] == 5);
    // Their reply, and the gold as what happened.
    const auto messages = world.takeMessages();
    REQUIRE(messages.size() == 2);
    CHECK(std::ranges::count(messages, true, &World::Message::happened) == 1);
    const auto happened = std::ranges::find(messages, true, &World::Message::happened);
    CHECK(happened->text.find("2000") != std::string::npos);
}

TEST_CASE("World moves its clock on with every step") {
    FakeMaps maps;
    World world(maps, kTravel, runningClock());
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.clock().setTime(0, 9.0f);
    for (int i = 0; i < 120; ++i) {
        REQUIRE(world.step({}, mm6r::rules::Movement{}, 1.0f / 60.0f).ok());
    }
    CHECK(world.clock().hour() == doctest::Approx(9.0f + (1.0f / 60.0f))); // a game minute in 2 s
}

TEST_CASE("World runs the events of timers as the clock goes") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    std::vector<std::byte> bytes;
    // A trap every 2 half-minutes (2 s at 30 game seconds a real second).
    addRecord(bytes, 7, 0, EvtOp::SetTimer, {0, 0, 0, 0, 0, 0, 2, 0, 0, 0});
    addRecord(bytes, 7, 1, EvtOp::StatusText, {0, 0, 0, 0});
    // A well: what clicking it does, then what its timer runs every day at 9:01.
    addRecord(bytes, 8, 0, EvtOp::StatusText, {1, 0, 0, 0});
    addRecord(bytes, 8, 1, EvtOp::Exit, {0});
    addRecord(bytes, 8, 2, EvtOp::OnLongTimer, {0, 0, 0, 9, 1, 0, 0, 0, 0, 0});
    addRecord(bytes, 8, 3, EvtOp::StatusText, {2, 0, 0, 0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {"Zap", "Refreshing", "Full again"}});
    World world(maps, kTravel, runningClock());
    world.clock().setTime(0, 9.0f);
    REQUIRE(world.enter("d01.blv", {}).ok());
    const auto run = [&world](float seconds) {
        std::vector<std::string> texts;
        for (int i = 0; i < static_cast<int>(seconds * 60.0f); ++i) {
            REQUIRE(world.step({}, mm6r::rules::Movement{}, 1.0f / 60.0f).ok());
            for (auto& text : said(world)) {
                texts.push_back(std::move(text));
            }
        }
        return texts;
    };
    // On the first visit the well's timer goes off at once (the exe's).
    CHECK(run(1.5f) == std::vector<std::string>{"Full again"});
    CHECK(run(1.0f) == std::vector<std::string>{"Zap", "Full again"}); // 2 s, a game minute
    CHECK(run(2.0f) == std::vector<std::string>{"Zap"});
    // The well's timer runs only what follows it; a click runs the rest.
    world.runEvent(8);
    CHECK(said(world) == std::vector<std::string>{"Refreshing"});

    // Waiting a day keeps the hour; each timer it passed runs once.
    const auto day = world.clock().day();
    const auto hour = world.clock().hour();
    world.wait(mm6r::game::GameClock::kMinutesPerDay);
    CHECK(world.clock().day() == day + 1);
    CHECK(world.clock().hour() == doctest::Approx(hour));
    CHECK(said(world) == std::vector<std::string>{"Zap", "Full again"});
}

TEST_CASE("World sets off a long timer without an interval as the party arrives, first or a day after") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    std::vector<std::byte> bytes;
    // A well filled each month, and a trap every 2 half-minutes, which waits.
    addRecord(bytes, 8, 0, EvtOp::OnLongTimer, {0, 1, 0, 0, 0, 0, 0, 0, 0, 0});
    addRecord(bytes, 8, 1, EvtOp::StatusText, {0, 0, 0, 0});
    addRecord(bytes, 9, 0, EvtOp::SetTimer, {0, 0, 0, 0, 0, 0, 2, 0, 0, 0});
    addRecord(bytes, 9, 1, EvtOp::StatusText, {1, 0, 0, 0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {"Full again", "Zap"}});
    World world(maps, kTravel, runningClock());
    world.clock().setTime(0, 9.0f);
    const auto saidNext = [&world] {
        REQUIRE(world.step({}, mm6r::rules::Movement{}, 1.0f / 60.0f).ok());
        return said(world);
    };
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(saidNext() == std::vector<std::string>{"Full again"});
    CHECK(saidNext().empty());
    // Back within a day: the timer waits for its month.
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.wait(60);
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(saidNext().empty());
    // Back a day later: at once again.
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.wait(mm6r::game::GameClock::kMinutesPerDay);
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(saidNext() == std::vector<std::string>{"Full again"});
}

TEST_CASE("game: the monsters of New Sorpigal have their hit points in its state" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enterAtStart("OutE3.Odm").ok());
    const auto monsters = world.monsters();
    REQUIRE_FALSE(monsters.empty());
    for (const auto& monster : monsters) {
        CHECK(monster.hitPoints > 0);
    }
}

TEST_CASE("game: the spells of Spells.txt come with the maps, eleven to a school" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto& spells = maps.value().spells();
    CHECK(spells.spells().size() == 99);
    const auto* first = spells.find(1);
    REQUIRE(first != nullptr);
    CHECK_FALSE(first->name.empty());
    const auto* twelfth = spells.find(12);
    REQUIRE(twelfth != nullptr);
    CHECK(twelfth->inSchool == 1); // the first of the second school
}

TEST_CASE("game: the timers of New Sorpigal are set as it loads" * doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto clock = mm6r::rules::loadClock(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(clock.ok());
    World world(maps.value(), kTravel, clock.value());
    REQUIRE(world.enterAtStart("OutE3.Odm").ok());
    // Its two wells, the event of the day and the spell every 10 half-minutes.
    CHECK(world.timers() == 4);
    // The first step fills the draughts of the fountains and the wells, as
    // their timers go off on the first visit (map variables 154, 155 and 175).
    REQUIRE(world.step({}, mm6r::rules::Movement{}, 1.0f / 60.0f).ok());
    const auto variables = world.mapVariables();
    REQUIRE(variables.size() == 200);
    const auto variable = [&variables](std::size_t number) {
        return static_cast<int>(
            variables[number - static_cast<std::size_t>(mm6r::data::EvtVariable::FirstMapVariable)]);
    };
    CHECK(variable(154) > 0);
    CHECK(variable(155) > 0);
    CHECK(variable(175) > 0);
}

namespace {

// dobjlist.bin with one object kind: `id`, radius 64, height 16.
mm6r::data::ObjectList objectKind(std::uint16_t id) {
    std::vector<std::byte> bytes(4 + 52);
    bytes[0] = std::byte{1};
    const auto put16 = [&bytes](std::size_t at, std::uint16_t value) {
        bytes[at] = static_cast<std::byte>(value & 0xFFU);
        bytes[at + 1] = static_cast<std::byte>(value >> 8U);
    };
    put16(4 + 32, id);
    put16(4 + 34, 64);
    put16(4 + 36, 16);
    return mm6r::data::ObjectList::parse(bytes).value();
}

// A raw object of a map state: an item of kind `kind` at `position`.
mm6r::data::DlvObject groundItem(std::uint16_t kind, std::int32_t item,
                                 std::array<std::int32_t, 3> position) {
    mm6r::data::DlvObject object;
    object.kind = kind;
    object.item = item;
    object.position = position;
    return object;
}

} // namespace

TEST_CASE("World picks up the items on the ground and takes the items of a chest") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    // A longbow on the floor in front of the wall, and one without its kind.
    maps.indoorMap.state.objects = {groundItem(12, 42, {200, 0, 0}), groundItem(0, 1, {200, 300, 0})};
    // A chest with a longsword and a random item of level 1.
    mm6r::data::DlvChest chest;
    chest.items[0] = std::byte{1};
    for (std::size_t i = 0; i < 4; ++i) {
        chest.items[28 + i] = std::byte{0xFF};
    }
    maps.indoorMap.state.chests = {chest};
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("1\tlsword1\tLongsword\t50\t\t\t\t\t\t\tSword\t12\r\n"
                                    "42\tbow1\tLongbow\t100\t\t\t\t\t\t\tBow\t12\r\n",
                                    "ITEMS.TXT")
            .value());
    maps.objectKinds = objectKind(12);
    // At treasure level 1 only the longbow comes.
    maps.bonusTables.random.items = {{.number = 42, .chance = {7, 0, 0, 0, 0, 0}}};
    maps.globalText = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("471\tYou found an item (%s)!\r\n", "GLOBAL.TXT").value());
    std::vector<std::byte> bytes;
    addRecord(bytes, 9, 0, EvtOp::OpenChest, {0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    REQUIRE(world.groundItems().size() == 2);
    CHECK(world.groundItems()[0].kind == 12);
    CHECK(world.groundItems()[1].kind == 12); // the kind of its item, its own being 0
    CHECK(world.groundItems()[0].position == Vec3(200.0f, 0.0f, 0.0f));
    const auto changes = world.groundChanges();

    // Pointing at the bow names it; clicking it picks it up.
    const Vec3 eye(600.0f, 0.0f, 170.0f); // at the height of the eyes, the bow at the feet
    const Vec3 west(-1.0f, 0.0f, 0.0f);
    CHECK(world.hint(eye, west, 1000.0f) == "Longbow");
    CHECK(world.pointed(eye, west, 1000.0f).item == std::optional<std::size_t>(0));
    // Far off it is named only where the ray meets the bow itself, not the
    // column above it that the feet's reach gives.
    CHECK_FALSE(world.hint(eye, west, 100.0f).has_value());
    const auto down = glm::normalize(Vec3(200.0f, 0.0f, 0.0f) - eye);
    CHECK(world.hint(eye, down, 100.0f) == "Longbow");
    const auto stowed = world.stowedChanges();
    CHECK(world.act(eye, west, 1000.0f));
    CHECK(world.stowedChanges() != stowed);
    CHECK(bagNumbers(world) == std::vector<std::int32_t>{42});
    CHECK(said(world) == std::vector<std::string>{"You found an item (Longbow)!"});
    REQUIRE(world.groundItems().size() == 1);
    CHECK(world.groundChanges() != changes);
    // Behind it was the wall, without an event.
    CHECK_FALSE(world.act(eye, west, 1000.0f));

    // The chest gives its longsword and makes its random item.
    world.runEvent(9);
    takeAll(world);
    CHECK(bagNumbers(world) == std::vector<std::int32_t>{42, 1, 42});
    CHECK(said(world).empty()); // taken into the hand, nothing said
    world.runEvent(9);
    takeAll(world);
    CHECK(said(world).empty());
    CHECK(world.bag().size() == 3);

    // Away and back: what was picked up and taken stays gone till the map is
    // made anew.
    REQUIRE(world.enter("oute3.odm", {}).ok());
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(world.groundItems().size() == 1);
    world.runEvent(9);
    takeAll(world);
    CHECK(world.bag().size() == 3);
    world.setRefillDays([](std::string_view) { return std::optional(1); });
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.wait(mm6r::game::GameClock::kMinutesPerDay);
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(world.groundItems().size() == 2);
    world.runEvent(9);
    takeAll(world);
    CHECK(world.bag().size() == 5);
}

TEST_CASE("World picks up the nearest item in view within reach, one at a time") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    // Two longbows ahead to the west, at 300 and 450, and one behind.
    maps.indoorMap.state.objects = {groundItem(12, 42, {300, 0, 0}), groundItem(12, 42, {150, 0, 0}),
                                    groundItem(12, 42, {800, 0, 0})};
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("42\tbow1\tLongbow\t100\t\t\t\t\t\t\tBow\t12\r\n", "ITEMS.TXT").value());
    maps.objectKinds = objectKind(12);
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    const World::TriggerView westward{.eye = {600.0f, 0.0f, 170.0f}, .forward = {-1.0f, 0.0f, 0.0f}};
    REQUIRE(world.groundItems().size() == 3);
    CHECK(world.pickUpNearest(westward, 512.0f));
    REQUIRE(world.groundItems().size() == 2);
    CHECK(world.groundItems()[0].position.x == doctest::Approx(150.0f)); // the one at 300 went first
    // The one at 150 is 450 away: beyond a reach of 400, within 512.
    CHECK_FALSE(world.pickUpNearest(westward, 400.0f));
    CHECK(world.pickUpNearest(westward, 512.0f));
    // The one behind is not in view.
    CHECK_FALSE(world.pickUpNearest(westward, 512.0f));
    CHECK(world.groundItems().size() == 1);
}

TEST_CASE("World: the trigger acts on what is nearest where the party stands, the pointer aside") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable); // the door at x = 0, event 5
    maps.scripts.emplace_back("d01", doorScript());
    maps.indoorMap.state.objects = {groundItem(12, 42, {150, 0, 0})};
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("42\tbow1\tLongbow\t100\t\t\t\t\t\t\tBow\t12\r\n", "ITEMS.TXT").value());
    maps.objectKinds = objectKind(12);
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    // Looking west from 300, the bow at 150 is less deep than the door at 0: taken first.
    const World::TriggerView westward{.eye = {300.0f, 0.0f, 160.0f}, .forward = {-1.0f, 0.0f, 0.0f}};
    CHECK(world.actNearest(westward, 512.0f));
    CHECK(world.groundItems().empty());
    CHECK(world.doors()->state(0) != mm6r::game::DoorState::Opening);
    // Then the door, the pointer nowhere.
    CHECK(world.actNearest(westward, 512.0f));
    CHECK(world.doors()->state(0) == mm6r::game::DoorState::Opening);
    // Too deep, or out of view, nothing.
    CHECK_FALSE(world.actNearest(westward, 200.0f));
    const World::TriggerView eastward{.eye = {300.0f, 0.0f, 160.0f}, .forward = {1.0f, 0.0f, 0.0f}};
    CHECK_FALSE(world.actNearest(eastward, 512.0f));
    // Only the items: the door is left.
    CHECK_FALSE(world.actNearest(westward, 512.0f, World::Nearest::Lying));
}

TEST_CASE("World: the trigger takes nothing that a wall hides") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(0); // a wall at x = 0, no event
    maps.indoorMap.state.objects = {groundItem(12, 42, {-100, 0, 0})};
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("42\tbow1\tLongbow\t100\t\t\t\t\t\t\tBow\t12\r\n", "ITEMS.TXT").value());
    maps.objectKinds = objectKind(12);
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    const World::TriggerView westward{.eye = {300.0f, 0.0f, 160.0f}, .forward = {-1.0f, 0.0f, 0.0f}};
    CHECK_FALSE(world.actNearest(westward, 512.0f));
    CHECK(world.groundItems().size() == 1);
}

TEST_CASE("World: gold picked up from the ground is gold found, not an item of the bag") {
    FakeMaps maps;
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("197\tcoinsm\tGold\t0\tGold\tMisc\t0\t0\t1\t0\tGold\t12\r\n", "ITEMS.TXT")
            .value());
    maps.objectKinds = objectKind(12);
    maps.globalText = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("471\tYou found an item (%s)!\r\n", "GLOBAL.TXT").value());
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto objects = mm6r::rules::parseObjectRules(text, "mm6.json");
    REQUIRE(objects.ok());
    world.setObjectRules(objects.value());
    REQUIRE(world.throwItem({.number = 197, .special = 300}, {0.0f, 0.0f, 160.0f}, 0.0f));
    for (int i = 0; i < 1200 && world.groundItems()[0].moving; ++i) {
        REQUIRE(world.step({}, mm6r::rules::Movement{}, 1.0f / 60.0f).ok());
    }
    const auto at = world.groundItems()[0].position;
    CHECK(world.takeFoundGold() == 0);
    REQUIRE(world.pickUpNearest({.eye = at + Vec3(-200.0f, 0.0f, 160.0f)}, 512.0f));
    CHECK(world.groundItems().empty());
    CHECK(bagNumbers(world).empty());
    CHECK(said(world).empty()); // the game says it, with the hirelings' share
    CHECK(world.takeFoundGold() == 300);
    CHECK(world.takeFoundGold() == 0);
}

TEST_CASE("World: an item comes to the hand, what was there put away") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("42\tbow1\tLongbow\t100\t\t\t\t\t\t\tBow\t12\r\n", "ITEMS.TXT").value());
    maps.objectKinds = objectKind(12);
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {.position = {100.0f, 0.0f, 0.0f}}).ok());
    world.setItemShapes([](std::int32_t) { return mm6r::rules::ItemShape{.columns = 14, .rows = 9}; });
    for (auto& character : world.roster().characters) {
        character.items.assign(mm6r::rules::kItemSlots, {});
    }
    world.select(1);
    world.takeInHand({.number = 1});
    REQUIRE(world.held().has_value());
    CHECK(world.held().value_or(mm6r::rules::CharacterItem{}).number == 1);
    // Four bags, each full with one item: the first character's first,
    // whoever is selected; the next falls to the ground.
    world.takeInHand({.number = 2});
    CHECK(world.roster().characters[0].items[0].number == 1);
    world.takeInHand({.number = 3});
    world.takeInHand({.number = 4});
    world.takeInHand({.number = 42});
    CHECK(world.roster().characters[3].items[0].number == 4);
    CHECK(world.groundItems().empty());
    world.takeInHand({.number = 5});
    REQUIRE(world.groundItems().size() == 1);
    CHECK(world.groundItems()[0].item.number == 42);
    CHECK(world.carries(5));
    // Stowed with every bag full: into the hand.
    world.held().reset();
    world.putAway({.number = 6});
    REQUIRE(world.held().has_value());
    CHECK(world.held().value_or(mm6r::rules::CharacterItem{}).number == 6);
}

TEST_CASE("World: the character an item is put away to reacts, the selected one to no room") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {.position = {100.0f, 0.0f, 0.0f}}).ok());
    world.setItemShapes([](std::int32_t) { return mm6r::rules::ItemShape{.columns = 14, .rows = 9}; });
    for (auto& character : world.roster().characters) {
        character.items.assign(mm6r::rules::kItemSlots, {});
    }
    world.select(2);
    world.putAway({.number = 1});
    using Reactions = std::vector<std::pair<std::size_t, std::string>>;
    CHECK(world.takeReactions() == Reactions{{2, "received"}});
    world.putAway({.number = 2});
    world.putAway({.number = 3});
    world.putAway({.number = 4});
    CHECK(world.takeReactions() == Reactions{{3, "received"}, {0, "received"}, {1, "received"}});
    world.putAway({.number = 5});
    CHECK(world.takeReactions() == Reactions{{2, "noRoom"}});
}

TEST_CASE("World: gold an event gives is said as what happened, apart from what is said") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    FakeMaps maps;
    maps.globalText = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("467\tYou found %lu gold!\r\n", "GLOBAL.TXT").value());
    std::vector<std::byte> bytes;
    addRecord(bytes, 20, 0, EvtOp::ShowMessage, {0, 0, 0, 0});
    addRecord(bytes, 20, 1, EvtOp::Add, {static_cast<int>(EvtVariable::Gold), 200, 0, 0, 0});
    addRecord(bytes, 21, 0, EvtOp::Add, {static_cast<int>(EvtVariable::RandomGold), 1, 0, 0, 0});
    addRecord(bytes, 22, 0, EvtOp::Set, {static_cast<int>(EvtVariable::Gold), 5, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {"Well done"}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.roster().gold = 0;
    world.runEvent(20);
    CHECK(world.roster().gold == 200);
    const auto messages = world.takeMessages();
    REQUIRE(messages.size() == 2);
    CHECK(messages[0].text == "Well done");
    CHECK_FALSE(messages[0].happened);
    CHECK(messages[1].text == "You found 200 gold!");
    CHECK(messages[1].happened);
    world.runEvent(21);
    CHECK(said(world) == std::vector<std::string>{"You found 1 gold!"});
    world.runEvent(22);
    CHECK(said(world).empty());
}

TEST_CASE("World: an event waits for the answer to its question, or for a key") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    FakeMaps maps;
    std::vector<std::byte> bytes;
    const int map0 = static_cast<int>(EvtVariable::FirstMapVariable);
    // A riddle: right, the variable 1; wrong, 2.
    addRecord(bytes, 20, 0, EvtOp::ShowMessage, {0, 0, 0, 0});
    addRecord(bytes, 20, 1, EvtOp::Question, {1, 0, 0, 0, 2, 0, 0, 0, 3, 0, 0, 0, 5});
    addRecord(bytes, 20, 2, EvtOp::Question, {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 5});
    addRecord(bytes, 20, 3, EvtOp::Set, {map0, 2, 0, 0, 0});
    addRecord(bytes, 20, 4, EvtOp::Exit, {0});
    addRecord(bytes, 20, 5, EvtOp::Set, {map0, 1, 0, 0, 0});
    // A sign.
    addRecord(bytes, 21, 0, EvtOp::ShowMessage, {0, 0, 0, 0});
    addRecord(bytes, 21, 1, EvtOp::WaitForKey, {0});
    addRecord(bytes, 21, 2, EvtOp::Set, {map0, 7, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {"What am I?", "Answer?", "Time", "T"}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.prompt() == nullptr);
    world.runEvent(20);
    REQUIRE(world.prompt() != nullptr);
    CHECK(world.prompt()->text == "What am I?");
    CHECK(world.prompt()->question == "Answer?");
    CHECK(world.prompt()->typed);
    CHECK(said(world).empty()); // shown with the prompt
    world.answerPrompt("time");
    CHECK(world.prompt() == nullptr);
    CHECK(world.mapVariables()[0] == 1);
    world.runEvent(20);
    world.answerPrompt("no");
    CHECK(world.prompt() == nullptr); // the second question takes the same answer
    CHECK(world.mapVariables()[0] == 2);
    world.runEvent(21);
    REQUIRE(world.prompt() != nullptr);
    CHECK_FALSE(world.prompt()->typed);
    CHECK(world.prompt()->text == "What am I?");
    CHECK(world.mapVariables()[0] == 2);
    world.answerPrompt("");
    CHECK(world.mapVariables()[0] == 7);
}

TEST_CASE("World: events give random items, check skills, make faces and speak with people") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    FakeMaps maps;
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("1\ta\tSword\t0\tWeapon\tSword\t0\t0\t1\t0\tSword\t12\r\n"
                                    "2\tb\tRing\t0\tRing\tMisc\t0\t0\t1\t0\tRing\t12\r\n",
                                    "ITEMS.TXT")
            .value());
    maps.npcTable =
        mm6r::data::NpcTable::parse(mm6r::data::TabTable::parse("7\tAnn\t3\t0\t0\t0\t-1\t0\t0\t0\t0\t0\t0\r\n"
                                                                "8\tBo\t3\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\r\n",
                                                                "NPCdata.txt")
                                        .value());
    std::vector<std::byte> bytes;
    const int map0 = static_cast<int>(EvtVariable::FirstMapVariable);
    addRecord(bytes, 20, 0, EvtOp::GiveItem, {1, 40, 2, 0, 0, 0});
    addRecord(bytes, 21, 0, EvtOp::ForPlayer, {1});
    addRecord(bytes, 21, 1, EvtOp::CheckSkill, {2, 0, 8, 0, 0, 0, 3});
    addRecord(bytes, 21, 2, EvtOp::Exit, {0});
    addRecord(bytes, 21, 3, EvtOp::Set, {map0, 1, 0, 0, 0});
    addRecord(bytes, 22, 0, EvtOp::FaceExpression, {5, 13});
    addRecord(bytes, 23, 0, EvtOp::SpeakNpc, {8, 0, 0, 0});
    addRecord(bytes, 24, 0, EvtOp::SpeakNpc, {7, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.setItemKinds({{40, {.equip = {"Ring"}, .skills = {}}}});
    world.runEvent(20);
    CHECK(bagNumbers(world) == std::vector<std::int32_t>{2});

    world.roster().characters[1].skills.resize(3);
    world.roster().characters[1].skills[2] = {.level = 7, .mastery = mm6r::rules::Mastery::Basic};
    world.runEvent(21);
    CHECK(world.mapVariables()[0] == 0);
    world.roster().characters[1].skills[2].level = 8;
    world.runEvent(21);
    CHECK(world.mapVariables()[0] == 1);

    world.runEvent(22);
    CHECK(world.takeFaces() == std::vector<std::pair<std::size_t, int>>{{0, 13}, {1, 13}, {2, 13}, {3, 13}});
    CHECK(world.takeFaces().empty());

    // One who lives nowhere any more says nothing.
    world.runEvent(23);
    CHECK(world.house() == nullptr);
    world.runEvent(24);
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->number == World::kNpcTalk);
    CHECK(world.house()->name == "Ann");
    REQUIRE(world.people().size() == 1);
    CHECK(world.people()[0]->number == 7);
    world.leaveHouse();
    CHECK(world.house() == nullptr);
}

TEST_CASE("game: the obelisk of New Sorpigal is read, its shrine answers prayers in its month" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto clock = mm6r::rules::loadClock(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(clock.ok());
    World world(maps.value(), kTravel, clock.value());
    REQUIRE(world.enterAtStart("OutE3.Odm").ok());
    // The obelisk: its message waits for a key, then is noted.
    world.runEvent(240);
    REQUIRE(world.prompt() != nullptr);
    CHECK_FALSE(world.prompt()->text.empty());
    CHECK_FALSE(world.hasAutonote(93));
    world.answerPrompt({});
    CHECK(world.prompt() == nullptr);
    CHECK(world.hasAutonote(93));
    CHECK(world.hasQuestBit(374));
    // The shrine: luck in the seventh month, 10 the first time.
    const auto luck = [&world] {
        return world.roster()
            .characters[0]
            .statistics[static_cast<std::size_t>(mm6r::rules::Statistic::Luck)];
    };
    const int before = luck();
    world.runEvent(261);
    CHECK(luck() == before);
    world.clock().setTime(std::uint64_t{6} * 28, 12.0f);
    REQUIRE(world.clock().date().month == 6);
    world.runEvent(261);
    CHECK(luck() == before + 10);
    world.runEvent(261);
    CHECK(luck() == before + 10); // once a visit to it
}

TEST_CASE("game: a prisoner of a dungeon speaks with the party" * doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    // Event 22 of d03: Sharry Carnegie, whom NPCdata.txt puts in house -1.
    REQUIRE(world.enter("d03.blv", {}).ok());
    world.runEvent(22);
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->number == World::kNpcTalk);
    REQUIRE(world.people().size() == 1);
    CHECK(world.people()[0]->number == 193);
    CHECK(world.roster().followers == std::vector<std::uint32_t>{193}); // and goes with the party
}

TEST_CASE("World: events ask the date, count days, and put people with the party") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    FakeMaps maps;
    maps.npcTable = mm6r::data::NpcTable::parse(
        mm6r::data::TabTable::parse("7\tAnn\t3\t0\t0\t0\t-1\t64\t0\t0\t0\t0\t0\r\n", "NPCdata.txt").value());
    const auto run = [](World& world, std::uint16_t event) {
        world.runEvent(event);
        return world.mapVariables()[0];
    };
    std::vector<std::byte> bytes;
    const int map0 = static_cast<int>(EvtVariable::FirstMapVariable);
    // An event that sets the map's variable to 1 if the test passes, else to 2.
    const auto test = [&](std::uint16_t event, EvtVariable variable, int value) {
        addRecord(bytes, event, 0, EvtOp::Compare,
                  {static_cast<int>(variable), value & 0xFF, value >> 8, 0, 0, 3});
        addRecord(bytes, event, 1, EvtOp::Set, {map0, 2, 0, 0, 0});
        addRecord(bytes, event, 2, EvtOp::Exit, {0});
        addRecord(bytes, event, 3, EvtOp::Set, {map0, 1, 0, 0, 0});
    };
    test(20, EvtVariable::DayOfYear, 2);
    test(21, EvtVariable::Hour, 9);
    test(22, EvtVariable::Month, 0);
    test(23, EvtVariable::FirstDayCounter, 2);
    test(24, EvtVariable::Followers, 7);
    test(25, EvtVariable::Profession, 64);
    test(26, EvtVariable::CircusPrizes, 4);
    addRecord(bytes, 30, 0, EvtOp::Set, {static_cast<int>(EvtVariable::FirstDayCounter), 0, 0, 0, 0});
    addRecord(bytes, 31, 0, EvtOp::Set, {static_cast<int>(EvtVariable::Followers), 7, 0, 0, 0});
    addRecord(bytes, 32, 0, EvtOp::Subtract, {static_cast<int>(EvtVariable::Profession), 64, 0, 0, 0});
    addRecord(bytes, 33, 0, EvtOp::Add, {static_cast<int>(EvtVariable::Reputation), 50, 0, 0, 0});
    addRecord(bytes, 34, 0, EvtOp::Subtract, {static_cast<int>(EvtVariable::Reputation), 0xF4, 1, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.clock().setTime(0, 9);
    CHECK(run(world, 20) == 2);
    CHECK(run(world, 21) == 1);
    CHECK(run(world, 22) == 1);
    world.runEvent(30);
    world.wait(mm6r::game::GameClock::kMinutesPerDay);
    CHECK(run(world, 20) == 1);
    CHECK(run(world, 23) == 2);
    world.wait(mm6r::game::GameClock::kMinutesPerDay);
    CHECK(run(world, 23) == 1);

    CHECK(run(world, 24) == 2);
    world.runEvent(31);
    world.runEvent(31);
    CHECK(world.roster().followers == std::vector<std::uint32_t>{7});
    CHECK(run(world, 24) == 1);
    CHECK(run(world, 25) == 1);
    world.talkToFollower(7);
    REQUIRE(world.house() != nullptr);
    CHECK(world.people().size() == 1);
    world.leaveHouse();
    world.runEvent(32);
    CHECK(run(world, 24) == 2);
    CHECK(run(world, 25) == 2);

    CHECK(run(world, 26) == 2);
    world.roster().characters[0].items = {{.number = 470}, {.number = 471}};
    CHECK(run(world, 26) == 1);

    world.runEvent(33);
    CHECK(world.roster().reputation == 50);
    world.runEvent(34); // of 500 its low byte, 244
    CHECK(world.roster().reputation == -194);
}

TEST_CASE("World: events change the textures, bits and lights of a map; the bits are kept") {
    using mm6r::data::BlvFace;
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    maps.indoorMap.geometry.lights.resize(1);
    std::vector<std::byte> bytes;
    addRecord(bytes, 20, 0, EvtOp::SetTexture, {0, 0, 0, 0, 'l', 'a', 'v', 'a', 0});
    addRecord(bytes, 21, 0, EvtOp::SetFaceBit, {0, 0, 0, 0, 0, 0x20, 0, 0x20, 1}); // invisible, untouchable
    addRecord(bytes, 22, 0, EvtOp::SetLight, {0, 0, 0, 0, 0});
    addRecord(bytes, 23, 0, EvtOp::SetLight, {0, 0, 0, 0, 1});
    addRecord(bytes, 24, 0, EvtOp::SetTexture, {9, 0, 0, 0, 'x', 0}); // no such face
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    const auto face = [&world]() -> const BlvFace& { return world.indoor()->geometry.faces[0]; };
    auto changes = world.faceChanges();
    world.runEvent(20);
    CHECK(face().texture == "lava");
    CHECK(world.faceChanges() == ++changes);
    world.runEvent(20);
    CHECK(world.faceChanges() == changes); // already so
    world.runEvent(24);
    CHECK(world.faceChanges() == changes);
    CHECK_FALSE(face().invisible());
    world.runEvent(21);
    CHECK(face().invisible());
    CHECK(face().untouchable());
    CHECK(world.faceChanges() == ++changes);
    world.runEvent(22);
    CHECK((world.indoor()->geometry.lights[0].flags & mm6r::data::BlvLight::kOff) != 0);
    world.runEvent(23);
    CHECK((world.indoor()->geometry.lights[0].flags & mm6r::data::BlvLight::kOff) == 0);
    // Away and back: the bits as they were left, the texture the map's.
    REQUIRE(world.enter("oute3.odm", {}).ok());
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(face().untouchable());
    CHECK(face().texture.empty());
}

TEST_CASE("World throws an item from the hand: it flies, comes to rest and lies as it was") {
    FakeMaps maps;
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("42\tbow1\tLongbow\t100\t\t\t\t\t\t\tBow\t12\r\n", "ITEMS.TXT").value());
    maps.objectKinds = objectKind(12);
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto objects = mm6r::rules::parseObjectRules(text, "mm6.json");
    REQUIRE(objects.ok());
    world.setObjectRules(objects.value());

    const mm6r::rules::CharacterItem bow{.number = 42, .flags = mm6r::rules::kIdentified};
    REQUIRE(world.throwItem(bow, {0.0f, 0.0f, 160.0f}, 0.0f));
    REQUIRE(world.groundItems().size() == 1);
    CHECK(world.groundItems()[0].moving);
    CHECK(world.groundItems()[0].kind == 12);
    CHECK(world.groundItems()[0].velocity.z > 0.0f); // up and east
    CHECK(world.groundItems()[0].velocity.x > 0.0f);
    for (int i = 0; i < 1200 && world.groundItems()[0].moving; ++i) {
        REQUIRE(world.step({}, mm6r::rules::Movement{}, 1.0f / 60.0f).ok());
    }
    const auto& lying = world.groundItems()[0];
    CHECK_FALSE(lying.moving);
    CHECK(lying.position.x > 100.0f);
    CHECK(lying.position.z == doctest::Approx(1.0f)); // on the level ground of the map
    CHECK(lying.item.flags == mm6r::rules::kIdentified);
    // An item without an object kind is not thrown.
    CHECK_FALSE(world.throwItem({.number = 7}, {0.0f, 0.0f, 160.0f}, 0.0f));
}

namespace {

// The last entry of the log of the actions, by its name; what changed of the
// party without one, if anything did.
std::string lastLogged(const World& world) {
    if (const auto missed = world.unloggedChanges(); !missed.empty()) {
        return "not logged: " + missed.front();
    }
    const auto entries = world.actionLog().entries();
    return entries.empty() ? std::string() : std::string(mm6r::game::actionInfo(entries.back().action).name);
}

} // namespace

TEST_CASE("World: an item that leaves the hand, thrown or into a chest, has its entry in the log") {
    FakeMaps maps;
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("42\tbow1\tLongbow\t100\t\t\t\t\t\t\tBow\t12\r\n", "ITEMS.TXT").value());
    maps.objectKinds = objectKind(12);
    maps.indoorMap = doorRoom(0);
    maps.indoorMap.state.chests = {mm6r::data::DlvChest{}};
    std::vector<std::byte> bytes;
    addRecord(bytes, 9, 0, mm6r::data::EvtOp::OpenChest, {0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    // No bag has room for the bow; the chest has.
    bool roomy = false;
    world.setItemShapes([&roomy](std::int32_t number) {
        return number == 42 && !roomy ? mm6r::rules::ItemShape{.columns = 99, .rows = 99}
                                      : mm6r::rules::ItemShape{};
    });
    const mm6r::rules::CharacterItem bow{.number = 42};
    world.held() = bow;
    world.logAction(mm6r::game::Action::Joined);
    // Put away for another: thrown, as no bag takes it.
    world.takeInHand({.number = 7});
    REQUIRE(world.groundItems().size() == 1);
    REQUIRE(world.actionLog().entries().size() == 2);
    CHECK(mm6r::game::actionInfo(world.actionLog().entries()[1].action).name == "throw");
    CHECK(world.actionLog().entries()[1].changes.size() == 1); // the bow gone, the other not there yet
    roomy = true;
    world.held() = bow;
    world.logAction(mm6r::game::Action::Joined);
    world.runEvent(9);
    REQUIRE(world.openedChest() != nullptr);
    world.takeInHand({.number = 7});
    REQUIRE(world.openedChest()->items.size() == 1);
    CHECK(mm6r::game::actionInfo(world.actionLog().entries().back().action).name == "intoChest");
    CHECK(world.actionLog().entries().back().changes.size() == 1);
    // By a click of the player's.
    world.held() = bow;
    world.logAction(mm6r::game::Action::Joined);
    REQUIRE(world.putHeldIntoChest());
    CHECK_FALSE(world.held().has_value());
    CHECK(lastLogged(world) == "intoChest");
    world.held() = bow;
    world.logAction(mm6r::game::Action::Joined);
    REQUIRE(world.throwHeld({0.0f, 0.0f, 160.0f}, 0.0f));
    CHECK_FALSE(world.held().has_value());
    CHECK(lastLogged(world) == "throw");
    CHECK_FALSE(world.throwHeld({0.0f, 0.0f, 160.0f}, 0.0f));
    CHECK_FALSE(world.putHeldIntoChest());
}

TEST_CASE("game: the items on the ground of New Sorpigal" * doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enterAtStart("OutE3.Odm").ok());
    REQUIRE_FALSE(world.groundItems().empty());
    for (const auto& item : world.groundItems()) {
        CHECK(maps.value().items().find(item.item.number) != nullptr);
        CHECK(maps.value().objects().byId(item.kind) != nullptr);
    }
}

namespace {

// The arguments of a MoveToMap record: x, y, z, yaw, no pitch or speed, the
// entrance (0 none), no dialog, and the map ("0": the same).
std::vector<int> moveArgs(std::int32_t x, std::int32_t y, std::int32_t z, std::int32_t yaw,
                          std::string_view map, int entrance = 0, int dialog = 0) {
    std::vector<int> args;
    for (const std::int32_t value : {x, y, z, yaw, 0, 0}) {
        for (unsigned i = 0; i < 4; ++i) {
            args.push_back(static_cast<int>((static_cast<std::uint32_t>(value) >> (8U * i)) & 0xFFU));
        }
    }
    args.push_back(entrance);
    args.push_back(dialog);
    for (const char c : map) {
        args.push_back(c);
    }
    args.push_back(0);
    return args;
}

// A room whose clickable door runs event 5: a MoveToMap with `move`.
FakeMaps roomWithMove(const std::vector<int>& move) {
    FakeMaps maps;
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
    // A record: length, event 5, step 0, the opcode, the arguments.
    std::vector<std::byte> script;
    script.push_back(static_cast<std::byte>(4 + move.size()));
    script.push_back(std::byte{5});
    script.push_back(std::byte{0});
    script.push_back(std::byte{0});
    script.push_back(static_cast<std::byte>(mm6r::data::EvtOp::MoveToMap));
    for (const int value : move) {
        script.push_back(static_cast<std::byte>(value));
    }
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(script, "d01.evt").value(),
                                     .strings = {}});
    return maps;
}

} // namespace

TEST_CASE("World moves the party where an event sends it, on the same map") {
    const auto maps = roomWithMove(moveArgs(250, -40, 0, 512, "0"));
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    const auto loads = world.mapLoads();
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(world.mapFile() == "d01.blv");
    CHECK(world.mapLoads() == loads);
    CHECK(world.party().position.x == doctest::Approx(250.0f));
    CHECK(world.party().position.y == doctest::Approx(-40.0f));
    CHECK(world.party().yaw == doctest::Approx(std::numbers::pi_v<float> / 2.0f));
}

TEST_CASE("World leaves the party where it is when an event sends it to 0, 0, 0 of the same map") {
    // As the doors of castles: their entrance shown, then the throne room (SpeakInHouse).
    const auto maps = roomWithMove(moveArgs(0, 0, 0, 0, "0"));
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {.position = {120.0f, 30.0f, 0.0f}, .yaw = 1.0f}).ok());
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(world.party().position.x == doctest::Approx(120.0f));
    CHECK(world.party().position.y == doctest::Approx(30.0f));
    CHECK(world.party().yaw == doctest::Approx(1.0f));
}

TEST_CASE("game: the door of Castle Ironfist lets the party into its throne room" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enter("outd3.odm", {.position = {-1000.0f, 2000.0f, 0.0f}, .yaw = 0.0f}).ok());
    world.runEvent(43); // its door: MoveToMap to 0, 0, 0 of the map with the entrance, then house 154
    // Its entrance is asked first (the exe's), then the event goes on into the throne room.
    REQUIRE(world.atEntrance());
    CHECK(world.house()->number == 153);
    CHECK(world.passageTarget().empty());
    REQUIRE(world.goThrough().ok());
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->number == 154);
    CHECK(world.mapFile() == "outd3.odm");
    CHECK(world.party().position.x == doctest::Approx(-1000.0f));
    CHECK(world.party().position.y == doctest::Approx(2000.0f));
}

TEST_CASE("World takes the party into another map where an event sends it") {
    const auto maps = roomWithMove(moveArgs(-1000, 2000, 30, 1024, "OutE3.Odm"));
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    const auto loads = world.mapLoads();
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(world.mapFile() == "oute3.odm");
    CHECK(world.mapLoads() == loads + 1);
    CHECK(world.party().position.x == doctest::Approx(-1000.0f));
    CHECK(world.party().position.y == doctest::Approx(2000.0f));
    CHECK(world.party().yaw == doctest::Approx(std::numbers::pi_v<float>));
}

TEST_CASE("World: a move to another map takes from its Party Start the numbers it names as 0") {
    const auto arrive = [](const std::vector<int>& move) {
        auto maps = roomWithMove(move);
        mm6r::data::BlvDecoration start;
        start.name = "Party Start";
        start.position = {1000, 2000, 30};
        start.rotation = 512; // a quarter turn
        maps.outdoorDecorations = {start};
        World world(maps, kTravel);
        REQUIRE(world.enter("d01.blv", {.position = {120.0f, 30.0f, 0.0f}, .yaw = 1.0f}).ok());
        REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
        if (world.leaving()) {
            REQUIRE(world.goThrough().ok());
        }
        REQUIRE(world.mapFile() == "oute3.odm");
        return world.party();
    };
    constexpr float kQuarter = std::numbers::pi_v<float> / 2.0f;
    const auto all = arrive(moveArgs(0, 0, 0, 0, "OutE3.Odm"));
    CHECK(all.position == Vec3(1000.0f, 2000.0f, 30.0f));
    CHECK(all.yaw == doctest::Approx(kQuarter));
    // A way out asked first (dialog 6), its yaw alone 0.
    const auto out = arrive(moveArgs(-700, 800, 96, 0, "OutE3.Odm", 0, 6));
    CHECK(out.position == Vec3(-700.0f, 800.0f, 96.0f));
    CHECK(out.yaw == doctest::Approx(kQuarter));
    const auto some = arrive(moveArgs(0, 800, 0, 1024, "OutE3.Odm"));
    CHECK(some.position == Vec3(1000.0f, 800.0f, 30.0f));
    CHECK(some.yaw == doctest::Approx(2.0f * kQuarter));
}

TEST_CASE("World: a move on the same map that names no direction keeps the party's") {
    const auto maps = roomWithMove(moveArgs(250, -40, 0, 0, "0"));
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {.position = {120.0f, 30.0f, 5.0f}, .yaw = 1.0f}).ok());
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(world.party().position == Vec3(250.0f, -40.0f, 0.0f));
    CHECK(world.party().yaw == doctest::Approx(1.0f));
}

TEST_CASE("World leaves the party where it is when the map an event sends it to is missing") {
    const auto maps = roomWithMove(moveArgs(-1000, 2000, 30, 1024, "nowhere.odm"));
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {.position = {100.0f, 0.0f, 0.0f}}).ok());
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(world.mapFile() == "d01.blv");
    CHECK(world.party().position.x == doctest::Approx(100.0f));
}

TEST_CASE("partyStart finds the Party Start decoration of a map") {
    mm6r::data::BlvDecoration tree;
    tree.name = "Tree";
    tree.position = {1, 2, 3};
    mm6r::data::BlvDecoration start;
    start.name = "party start"; // any letter case
    start.position = {100, -200, 30};
    start.rotation = 512; // a quarter turn
    const std::vector<mm6r::data::BlvDecoration> decorations{tree, start};
    const auto found = mm6r::game::partyStart(decorations);
    REQUIRE(found.has_value());
    const auto placement = found.value_or(mm6r::game::Placement{});
    CHECK(placement.position.x == doctest::Approx(100.0f));
    CHECK(placement.position.y == doctest::Approx(-200.0f));
    CHECK(placement.position.z == doctest::Approx(30.0f));
    CHECK(placement.yaw == doctest::Approx(std::numbers::pi_v<float> / 2.0f));
    CHECK_FALSE(mm6r::game::partyStart(std::span(decorations).first(1)).has_value());
    // Without a rotation it faces by its degrees.
    start.rotation = 0;
    start.unknown14[3] = 180;
    const auto turned = mm6r::game::partyStart(std::span(&start, 1));
    CHECK(turned.value_or(mm6r::game::Placement{}).yaw == doctest::Approx(std::numbers::pi_v<float>));
}

TEST_CASE("World::enterAtStart puts the party at the map's Party Start, and fails without one") {
    FakeMaps maps;
    World world(maps, kTravel);
    CHECK_FALSE(world.enterAtStart("oute3.odm").ok());
    CHECK(world.mapFile().empty());
    mm6r::data::BlvDecoration start;
    start.name = "Party Start";
    start.position = {1000, 2000, 0};
    maps.outdoorDecorations = {start};
    REQUIRE(world.enterAtStart("oute3.odm").ok());
    CHECK(world.party().position.x == doctest::Approx(1000.0f));
    CHECK(world.party().position.y == doctest::Approx(2000.0f));
}

TEST_CASE("World::travel passes the days on the road and arrives at the Party Start") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    mm6r::data::BlvDecoration start;
    start.name = "Party Start";
    start.position = {-3000, 500, 0};
    maps.outdoorDecorations = {start};
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
    maps.houseTable = mm6r::data::HouseTable::parse(
        mm6r::data::TabTable::parse("48\t48\tStables\tE3\t45\tCoach\tAaron\tStablemaster\t0\t0\t0\t0\t1\t"
                                    "\"New Sorpigal E3,M,W,F,2\"\t-\t-\t\t\t5\t18\r\n",
                                    "2DEvents.txt")
            .value());
    std::vector<std::byte> door;
    addRecord(door, 5, 0, EvtOp::SpeakInHouse, {48, 0, 0, 0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(door, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    world.clock().setTime(3, 10.5f);
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    REQUIRE(world.house() != nullptr);

    CHECK_FALSE(world.travel("nowhere.odm", 2).ok());
    CHECK(world.clock().day() == 3);
    CHECK(world.house() != nullptr);

    REQUIRE(world.travel("oute3.odm", 2).ok());
    CHECK(world.mapFile() == "oute3.odm");
    CHECK(world.house() == nullptr);
    CHECK(world.clock().day() == 5);
    CHECK(world.clock().hour() == doctest::Approx(10.5f));
    CHECK(world.party().position.x == doctest::Approx(-3000.0f));

    // Where the rules say the journey arrives, it arrives there.
    REQUIRE(world.enter("d01.blv", {}).ok());
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    REQUIRE(world.travel("oute3.odm", 2, Placement{.position = {700.0f, 800.0f, 0.0f}, .yaw = 1.0f}).ok());
    CHECK(world.party().position.x == doctest::Approx(700.0f));
    CHECK(world.party().position.y == doctest::Approx(800.0f));
    CHECK(world.party().yaw == doctest::Approx(1.0f));
}

TEST_CASE("World enters a map by its file name") {
    const FakeMaps maps;
    World world(maps, kTravel);
    CHECK(world.mapFile().empty());
    CHECK(world.outdoor() == nullptr);
    CHECK(world.indoor() == nullptr);

    REQUIRE(world.enter("OutE3.Odm", {.position = {100.0f, 200.0f, 160.0f}, .yaw = 1.5f}).ok());
    CHECK(world.mapFile() == "oute3.odm");
    CHECK(maps.requests.back() == "oute3");
    CHECK(world.outdoor() != nullptr);
    CHECK(world.indoor() == nullptr);
    CHECK(world.party().position.y == doctest::Approx(200.0f));
    CHECK(world.party().yaw == doctest::Approx(1.5f));

    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(world.mapFile() == "d01.blv");
    CHECK(world.indoor() != nullptr);
    CHECK(world.outdoor() == nullptr);
}

TEST_CASE("World keeps its state when a map fails to load") {
    const FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {.position = Vec3(5.0f)}).ok());
    CHECK_FALSE(world.enter("nowhere.odm", {}).ok());
    CHECK_FALSE(world.enter("readme.txt", {}).ok()); // neither *.odm nor *.blv
    CHECK(world.mapFile() == "oute3.odm");
    CHECK(world.outdoor() != nullptr);
    CHECK(world.party().position.x == doctest::Approx(5.0f));
}

TEST_CASE("World::leap throws the party up, its landing hurting no one (Jump)") {
    const FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {.position = {0.0f, 0.0f, 160.0f}, .yaw = 3.0f}).ok());
    mm6r::rules::Movement movement;
    movement.gravity = 640.0f;
    REQUIRE(world.step({}, movement, 0.1f).ok());
    const float ground = world.party().position.z;
    world.leap(1000.0f);
    CHECK(world.airborne());
    float highest = ground;
    float fell = -1.0f;
    for (int i = 0; i < 400 && world.airborne(); ++i) {
        const auto stepped = world.step({}, movement, 0.01f);
        REQUIRE(stepped.ok());
        highest = std::max(highest, world.party().position.z);
        fell = stepped.value().fell;
    }
    CHECK_FALSE(world.airborne());
    CHECK(highest - ground == doctest::Approx(1000.0f * 1000.0f / (2.0f * 640.0f)).epsilon(0.02));
    CHECK(fell == doctest::Approx(0.0f)); // no fall
}

TEST_CASE("World::crossEdge holds a flying party at the edge, as over water") {
    const FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {.position = {0.0f, 0.0f, 160.0f}, .yaw = 3.0f}).ok());
    mm6r::rules::Movement movement;
    movement.speed = 384.0f;
    movement.flyCeiling = 3000.0f;
    movement.flyRunFactor = 4.0f;
    REQUIRE(world.step({.fly = true, .rise = 1.0f}, movement, 0.1f).ok());
    REQUIRE(world.body().flying);
    // West of New Sorpigal: in the air the way is not offered (read from the exe:
    // it does not go), and the party stays at the edge.
    world.placeParty({.position = {-22600.0f, 700.0f, 500.0f}, .yaw = 3.0f});
    const auto crossed = world.crossEdge();
    REQUIRE(crossed.ok());
    CHECK_FALSE(crossed.value());
    CHECK_FALSE(world.leaving());
    CHECK(world.mapFile() == "oute3.odm");
    CHECK(world.party().position.x == doctest::Approx(-22528.0f));
}

TEST_CASE("World::crossEdge moves the party to the neighbouring map") {
    const FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {.position = {0.0f, 0.0f, 160.0f}, .yaw = 3.0f}).ok());

    // Inside: nothing happens.
    auto crossed = world.crossEdge();
    REQUIRE(crossed.ok());
    CHECK_FALSE(crossed.value());

    // Healed on the way as by Rest & Heal: counted here.
    int heals = 0;
    world.setHealer([&heals](mm6r::rules::Character&) { ++heals; });

    // West of New Sorpigal lies Castle Ironfist: asked first, 5 days (the exe's).
    world.placeParty({.position = {-22600.0f, 700.0f, 160.0f}, .yaw = 3.0f});
    world.roster().food = 7;
    world.roster().daysWithoutRest = 1;
    const auto before = world.clock().ticks();
    crossed = world.crossEdge();
    REQUIRE(crossed.ok());
    CHECK_FALSE(crossed.value());
    REQUIRE(world.leaving());
    CHECK(world.walkDays() == 5);
    CHECK(world.passageTarget() == "outd3.odm");
    CHECK(world.mapFile() == "oute3.odm");
    REQUIRE(world.goThrough().ok());
    CHECK(world.mapFile() == "outd3.odm");
    // As far inside the opposite edge as it went past this one.
    CHECK(world.party().position.x == doctest::Approx(-22600.0f + 45056.0f));
    CHECK(world.party().position.y == doctest::Approx(700.0f));
    CHECK(world.party().yaw == doctest::Approx(3.0f));
    CHECK(world.clock().ticks() - before == 5ULL * 24 * 60 * 256);
    CHECK(world.roster().food == 2);
    // With food: healed twice (the exe's), the days without rest kept.
    CHECK(heals == 8);
    CHECK(world.roster().daysWithoutRest == 1);
    CHECK(world.roster().characters[0].conditions[1] == 0);

    // Back east, short of food: healed twice, everyone weak, a day without
    // rest more, no food left.
    world.placeParty({.position = {22600.0f, 700.0f, 160.0f}});
    REQUIRE(world.crossEdge().ok());
    REQUIRE(world.goThrough().ok());
    CHECK(world.mapFile() == "oute3.odm");
    CHECK(world.roster().food == 0);
    CHECK(world.roster().characters[0].conditions[1] != 0);
    CHECK(heals == 16);
    CHECK(world.roster().daysWithoutRest == 2);

    // Without any food: healed once, weak again.
    world.roster().characters[0].conditions[1] = 0;
    world.placeParty({.position = {-22600.0f, 700.0f, 160.0f}, .yaw = 3.0f});
    REQUIRE(world.crossEdge().ok());
    REQUIRE(world.goThrough().ok());
    CHECK(heals == 20);
    CHECK(world.roster().characters[0].conditions[1] != 0);
    CHECK(world.roster().daysWithoutRest == 3);
    world.placeParty({.position = {22600.0f, 700.0f, 160.0f}});
    REQUIRE(world.crossEdge().ok());
    REQUIRE(world.goThrough().ok());

    // Not going: back at the edge.
    world.placeParty({.position = {-22600.0f, 700.0f, 160.0f}});
    REQUIRE(world.crossEdge().ok());
    world.leaveHouse();
    CHECK(world.mapFile() == "oute3.odm");
    CHECK(world.party().position.x == doctest::Approx(-22528.0f));
}

TEST_CASE("World::crossEdge goes to the diagonal map across a corner") {
    const FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.placeParty({.position = {-22600.0f, 22600.0f, 0.0f}});
    REQUIRE(world.crossEdge().ok());
    REQUIRE(world.goThrough().ok());
    CHECK(world.mapFile() == "outd2.odm");
    CHECK(world.party().position.x == doctest::Approx(-22600.0f + 45056.0f));
    CHECK(world.party().position.y == doctest::Approx(22600.0f - 45056.0f));
}

TEST_CASE("World::crossEdge holds the party at the border of the world") {
    const FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.placeParty({.position = {23000.0f, -30000.0f, 50.0f}}); // past east and south: no maps there
    const auto crossed = world.crossEdge();
    REQUIRE(crossed.ok());
    CHECK_FALSE(crossed.value());
    CHECK(world.mapFile() == "oute3.odm");
    CHECK(world.party().position.x == doctest::Approx(22528.0f));
    CHECK(world.party().position.y == doctest::Approx(-22528.0f));
    CHECK(world.party().position.z == doctest::Approx(50.0f));
}

TEST_CASE("World::crossEdge cannot walk the sea between maps") {
    FakeMaps maps;
    maps.waterMaps = {"oute2"};
    World world(maps, kTravel);
    REQUIRE(world.enter("oute2.odm", {}).ok());
    world.placeParty({.position = {-22600.0f, 0.0f, 0.0f}});
    const auto crossed = world.crossEdge();
    REQUIRE(crossed.ok());
    CHECK_FALSE(crossed.value());
    CHECK(world.mapFile() == "oute2.odm");
    CHECK(world.party().position.x == doctest::Approx(-22528.0f));
}

TEST_CASE("surroundingsOf gives the terrain outdoors and the floors indoors") {
    const FakeMaps maps;
    World world(maps, kTravel);
    const mm6r::rules::Movement movement{.speed = 800.0f,
                                         .runFactor = 2.0f,
                                         .backFactor = 1.0f,
                                         .strafeFactor = 1.0f,
                                         .turnRate = 3.0f,
                                         .eyeHeight = 160.0f,
                                         .gravity = 2000.0f,
                                         .jumpSpeed = 600.0f,
                                         .radius = 40.0f,
                                         .height = 192.0f,
                                         .stepHeight = 32.0f,
                                         .steepRise = 512.0f,
                                         .reach = 384.0f,
                                         .fallHeight = 512.0f,
                                         .fallDamagePercent = 10.0f,
                                         .steepestClimb = 0.7853982f,
                                         .runsAllWays = false,
                                         .followsSlopesDown = true};
    CHECK_FALSE(mm6r::game::surroundingsOf(world, movement).ground(Vec3(0.0f)).has_value());
    REQUIRE(world.enter("oute3.odm", {}).ok());
    const auto ground = mm6r::game::surroundingsOf(world, movement).ground(Vec3(0.0f));
    CHECK(ground
              .value_or(mm6r::game::Ground{
                  .height = -1.0f, .steep = false, .water = true, .normal = Vec3(0.0f, 0.0f, 1.0f)})
              .height == doctest::Approx(0.0f));
    CHECK_FALSE(ground
                    .value_or(mm6r::game::Ground{
                        .height = 0.0f, .steep = false, .water = true, .normal = Vec3(0.0f, 0.0f, 1.0f)})
                    .water);
    REQUIRE(world.enter("d01.blv", {}).ok());
    // The fake indoor map is empty: no floor anywhere.
    CHECK_FALSE(mm6r::game::surroundingsOf(world, movement).ground(Vec3(0.0f)).has_value());
}

namespace {

const mm6r::rules::Movement kMovement{.speed = 600.0f,
                                      .runFactor = 2.0f,
                                      .backFactor = 1.0f,
                                      .strafeFactor = 1.0f,
                                      .turnRate = 3.0f,
                                      .eyeHeight = 160.0f,
                                      .gravity = 2000.0f,
                                      .jumpSpeed = 600.0f,
                                      .radius = 40.0f,
                                      .height = 192.0f,
                                      .stepHeight = 32.0f,
                                      .steepRise = 512.0f,
                                      .reach = 384.0f,
                                      .fallHeight = 512.0f,
                                      .fallDamagePercent = 10.0f,
                                      .steepestClimb = 0.7853982f,
                                      .runsAllWays = false,
                                      .followsSlopesDown = true};

} // namespace

TEST_CASE("World sounds a door of its map's sound as it moves and the next as it stops") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
    maps.scripts.emplace_back("d01", doorScript());
    World world(maps, kTravel);
    mm6r::rules::SoundRules sounds;
    sounds.doors = {0, 0, 404};
    world.setSounds(sounds, [](std::string_view file) {
        return file == "d01.blv" ? std::optional<std::size_t>(2) : std::nullopt;
    });
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(world.doorSound() == 404);
    CHECK(world.movingDoors().empty());
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    REQUIRE(world.movingDoors().size() == 1);
    CHECK(world.movingDoors()[0].door == 0);
    (void)world.takeSounds();
    bool stopped = false;
    for (int i = 0; i < 60 * 128 && !stopped; ++i) {
        REQUIRE(world.step({}, kMovement, 1.0f / 128.0f).ok());
        for (const auto& sound : world.takeSounds()) {
            stopped = stopped || (sound.id == 405 && sound.at.has_value());
        }
    }
    CHECK(stopped);
    CHECK(world.movingDoors().empty());
}

TEST_CASE("World::step moves the party by its input on the ground") {
    const FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {.position = {0.0f, 0.0f, 100.0f}, .yaw = 0.0f}).ok());
    // Standing still, the party falls to the ground of the flat map.
    for (int i = 0; i < 60; ++i) {
        REQUIRE(world.step({}, kMovement, 1.0f / 60.0f).ok());
    }
    CHECK(world.party().position.z == doctest::Approx(0.0f));
    CHECK(world.body().onGround);
    // A tenth of a second forward, east.
    const auto stepped = world.step({.forward = 1.0f}, kMovement, 0.1f);
    REQUIRE(stepped.ok());
    CHECK_FALSE(stepped.value().mapChanged);
    CHECK(world.party().position.x == doctest::Approx(60.0f));
    CHECK(world.party().position.y == doctest::Approx(0.0f));
}

TEST_CASE("World::step takes the party over the edge into the next map") {
    const FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {.position = {-22520.0f, 0.0f, 0.0f}, .yaw = std::numbers::pi_v<float>})
                .ok());
    const auto stepped = world.step({.forward = 1.0f}, kMovement, 0.1f);
    REQUIRE(stepped.ok());
    CHECK_FALSE(stepped.value().mapChanged); // asked first
    REQUIRE(world.leaving());
    REQUIRE(world.goThrough().ok());
    CHECK(world.mapFile() == "outd3.odm");
    CHECK(world.party().position.x > 22528.0f - 100.0f);
}

TEST_CASE("World::enter places the party at rest") {
    const FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {.position = {0.0f, 0.0f, 500.0f}}).ok());
    REQUIRE(world.step({}, kMovement, 0.1f).ok()); // falling
    CHECK(world.body().verticalSpeed < 0.0f);
    REQUIRE(world.enter("oute3.odm", {.position = {0.0f, 0.0f, 500.0f}}).ok());
    CHECK(world.body().verticalSpeed == doctest::Approx(0.0f));
}

TEST_CASE("World::step over a floor gone puts the party back, turned by the mouse each frame or not") {
    // A floor -100..100 each way that slides away to the east.
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    auto& geometry = maps.indoorMap.geometry;
    auto& door = maps.indoorMap.state.doors[0];
    const std::array<std::array<std::int16_t, 2>, 4> corners{
        {{-100, -100}, {100, -100}, {100, 100}, {-100, 100}}};
    for (std::size_t i = 0; i < corners.size(); ++i) {
        door.xOffsets[i] = geometry.vertices[i].x = corners[i][0];
        door.yOffsets[i] = geometry.vertices[i].y = corners[i][1];
        door.zOffsets[i] = geometry.vertices[i].z = 0;
    }
    geometry.faces[0].normal = {0, 0, 65536};
    geometry.faces[0].extra = 0;
    door.direction = {65536, 0, 0};
    door.state = static_cast<std::uint16_t>(mm6r::game::DoorState::Opening);
    for (const float turn : {0.0f, 0.01f}) {
        CAPTURE(turn);
        World world(maps, kTravel);
        REQUIRE(world.enter("d01.blv", {.position = {-50.0f, 0.0f, 3000.0f}}).ok());
        world.leap(0.0f); // in the air
        // As a frame of the game: the mouse turns the party, then it steps.
        const auto frames = [&] {
            for (int i = 0; i < 240; ++i) {
                auto turned = world.party();
                turned.yaw += turn;
                world.placeParty(turned);
                REQUIRE(world.step({}, kMovement, 1.0f / 60.0f).ok());
            }
        };
        frames();
        CHECK(world.party().position.z > 0.0f);
        // Placed elsewhere, it is not taken back there.
        world.placeParty({.position = {5000.0f, 0.0f, 3000.0f}});
        frames();
        CHECK(world.party().position.x == doctest::Approx(5000.0f));
    }
}

TEST_CASE("World::crossEdge does nothing indoors") {
    const FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {.position = {40000.0f, 0.0f, 0.0f}}).ok());
    const auto crossed = world.crossEdge();
    REQUIRE(crossed.ok());
    CHECK_FALSE(crossed.value());
    CHECK(world.party().position.x == doctest::Approx(40000.0f));
}

TEST_CASE("game: the doors and shops of New Sorpigal show their hints" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enter("OutE3.Odm", {}).ok());
    // From a little in front of every clickable face of a building whose
    // event has a hint or enters a house (whose hint is its name), looking at
    // its middle, the hint shows.
    const auto script = maps.value().script("oute3");
    REQUIRE(script.ok());
    const auto hasHint = [&](std::int16_t event) {
        bool hint = false;
        for (const auto& step : script.value().events.event(static_cast<std::uint16_t>(event))) {
            hint = hint || step.op == static_cast<std::uint8_t>(mm6r::data::EvtOp::Hint) ||
                   step.op == static_cast<std::uint8_t>(mm6r::data::EvtOp::SpeakInHouse);
        }
        return hint;
    };
    std::size_t clickable = 0;
    std::size_t hinted = 0;
    for (const auto& model : world.outdoor()->geometry.models) {
        for (const auto& face : model.faces) {
            if ((face.attributes & mm6r::data::OdmFace::kClickable) == 0 || face.event <= 0 ||
                face.vertices.empty() || !hasHint(face.event)) {
                continue;
            }
            ++clickable;
            Vec3 centre(0.0f);
            for (const auto id : face.vertices) {
                centre +=
                    Vec3(static_cast<float>(model.vertices[id][0]), static_cast<float>(model.vertices[id][1]),
                         static_cast<float>(model.vertices[id][2]));
            }
            centre /= static_cast<float>(face.vertices.size());
            const Vec3 normal = Vec3(static_cast<float>(face.normal[0]), static_cast<float>(face.normal[1]),
                                     static_cast<float>(face.normal[2])) /
                                65536.0f;
            hinted += world.hint(centre + (normal * 50.0f), -normal, 384.0f).has_value() ? 1 : 0;
        }
    }
    CHECK(clickable > 20);
    CHECK(hinted * 10 >= clickable * 9);
}

TEST_CASE("game: a lever and two house doors in the plane of a wall are clicked" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    // From a little in front of a face of `event`, looking at its middle.
    const auto clicked = [&](std::uint16_t event, const std::vector<Vec3>& points,
                             const std::array<std::int32_t, 3>& facing) {
        Vec3 centre(0.0f);
        for (const auto& point : points) {
            centre += point / static_cast<float>(points.size());
        }
        const Vec3 normal = Vec3(static_cast<float>(facing[0]), static_cast<float>(facing[1]),
                                 static_cast<float>(facing[2])) /
                            65536.0f;
        return world.pointed(centre + (normal * 50.0f), -normal, 384.0f).event == event;
    };
    REQUIRE(world.enter("d04.blv", {}).ok());
    REQUIRE(world.indoor() != nullptr);
    REQUIRE(world.doors() != nullptr);
    bool lever = false;
    const auto& inside = world.indoor()->geometry;
    for (const auto& face : inside.faces) {
        if ((face.attributes & mm6r::data::BlvFace::kClickable) != 0 &&
            face.extra < inside.faceExtras.size() && inside.faceExtras[face.extra].event == 52) {
            std::vector<Vec3> points;
            for (const auto id : face.vertices) {
                points.push_back(world.doors()->vertices()[id]);
            }
            lever = lever || clicked(52, points, face.normal);
        }
    }
    CHECK(lever);
    REQUIRE(world.enter("outb1.odm", {}).ok());
    REQUIRE(world.outdoor() != nullptr);
    for (const std::uint16_t event : {std::uint16_t{58}, std::uint16_t{60}}) {
        CAPTURE(event);
        bool door = false;
        for (const auto& model : world.outdoor()->geometry.models) {
            for (const auto& face : model.faces) {
                if ((face.attributes & mm6r::data::OdmFace::kClickable) != 0 && face.event == event) {
                    std::vector<Vec3> points;
                    for (const auto id : face.vertices) {
                        const auto& v = model.vertices[id];
                        points.emplace_back(static_cast<float>(v[0]), static_cast<float>(v[1]),
                                            static_cast<float>(v[2]));
                    }
                    door = door || clicked(event, points, face.normal);
                }
            }
        }
        CHECK(door);
    }
}

TEST_CASE("game: the events of New Sorpigal take the party into Gharik's Forge and back" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enterAtStart("OutE3.Odm").ok());
    world.runEvent(103); // the entrance of the forge, shown first
    if (world.atEntrance()) {
        REQUIRE(world.goThrough().ok());
    }
    CHECK(world.mapFile() == "d18.blv");
    world.runEvent(90); // its way out, asked first
    CHECK(world.leaving());
    REQUIRE(world.goThrough().ok());
    CHECK(world.mapFile() == "oute3.odm");
    CHECK(world.party().position.x == doctest::Approx(15585.0f));
    CHECK(world.party().position.y == doctest::Approx(11125.0f));
}

TEST_CASE("game: a move of a map's event arrives as the Party Start of the next stands where it names 0" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto startOf = [&maps](const char* file) {
        World there(maps.value(), kTravel);
        REQUIRE(there.enterAtStart(file).ok());
        return there.party();
    };
    World world(maps.value(), kTravel);
    REQUIRE(world.enter("outb3.odm", {}).ok());
    world.runEvent(91); // to New Sorpigal's map, all of it 0
    REQUIRE(world.mapFile() == "oute3.odm");
    CHECK(world.party().position == startOf("oute3.odm").position);
    CHECK(world.party().yaw == doctest::Approx(startOf("oute3.odm").yaw));

    // Ways out that name the place and no direction.
    REQUIRE(world.enter("d11.blv", {.position = Vec3(0.0f), .yaw = 1.0f}).ok());
    world.runEvent(60);
    REQUIRE(world.goThrough().ok());
    REQUIRE(world.mapFile() == "outd3.odm");
    CHECK(world.party().position == Vec3(-19677.0f, -17439.0f, 96.0f));
    CHECK(world.party().yaw == doctest::Approx(startOf("outd3.odm").yaw));
    REQUIRE(world.enter("d15.blv", {.position = Vec3(0.0f), .yaw = 1.0f}).ok());
    world.runEvent(50);
    REQUIRE(world.goThrough().ok());
    REQUIRE(world.mapFile() == "outc1.odm");
    CHECK(world.party().position == Vec3(-18638.0f, -5133.0f, 64.0f));
    CHECK(world.party().yaw == doctest::Approx(startOf("outc1.odm").yaw));
}

TEST_CASE("game: World loads the maps of games.lod" * doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enter("OutE3.Odm", {}).ok());
    REQUIRE(world.outdoor() != nullptr);
    CHECK_FALSE(world.outdoor()->geometry.models.empty());
    // New Sorpigal has walls and floors in its models, and trees among its decorations.
    CHECK(world.collider().wallCount() > 100);
    CHECK(world.collider().floorCount() > 10);
    CHECK(world.collider().cylinderCount() > 10);
    // A step west of where the original offers the way to Castle Ironfist (x -22528).
    world.placeParty({.position = {-22540.0f, -10498.0f, 64.0f}});
    const auto crossed = world.crossEdge();
    REQUIRE(crossed.ok());
    REQUIRE(world.leaving()); // asked first (the exe's)
    REQUIRE(world.goThrough().ok());
    CHECK(world.mapFile() == "outd3.odm");
    REQUIRE(world.enter("d01.blv", {}).ok());
    REQUIRE(world.indoor() != nullptr);
    CHECK_FALSE(world.indoor()->geometry.faces.empty());
    // Goblinwatch has walls and floors; the party start stands on a floor.
    CHECK(world.collider().wallCount() > 100);
    CHECK(world.collider().floorCount() > 10);
    for (const auto& decoration : world.indoor()->geometry.decorations) {
        if (decoration.name == "Party Start" || decoration.name == "party start") {
            const Vec3 start(static_cast<float>(decoration.position[0]),
                             static_cast<float>(decoration.position[1]),
                             static_cast<float>(decoration.position[2]));
            CHECK(world.collider().floorUnder(start, start.z + 32.0f).has_value());
            // From the start the party walks into the dungeon: the corridor ahead is neither
            // walled nor too low.
            const auto movement =
                mm6r::rules::loadMovement(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
            REQUIRE(movement.ok());
            mm6r::game::PartyBody body;
            body.placement.position = start;
            body.placement.yaw =
                static_cast<float>(decoration.rotation) * 2.0f * std::numbers::pi_v<float> / 2048.0f;
            const auto around = mm6r::game::surroundingsOf(world, movement.value());
            for (int i = 0; i < 30; ++i) {
                mm6r::game::stepParty(body, {.forward = 1.0f, .run = true}, movement.value(), 1.0f / 60.0f,
                                      around);
            }
            const Vec3 walked = body.placement.position - start;
            CHECK(std::hypot(walked.x, walked.y) > 200.0f);
        }
    }

    // Clicking a clickable face of a door from in front of it runs its event,
    // which sets the door moving.
    const auto* doors = world.doors();
    REQUIRE(doors != nullptr);
    REQUIRE(doors->count() > 0);
    const auto& geometry = world.indoor()->geometry;
    std::optional<std::size_t> clicked;
    for (const auto& door : world.indoor()->state.doors) {
        for (const auto id : door.faces) {
            const auto& candidate = geometry.faces[id];
            if (!clicked && (candidate.attributes & mm6r::data::BlvFace::kClickable) != 0 &&
                candidate.extra < geometry.faceExtras.size() &&
                geometry.faceExtras[candidate.extra].event != 0) {
                clicked = id;
            }
        }
    }
    REQUIRE(clicked.has_value());
    const auto& face = geometry.faces[clicked.value_or(0)];
    REQUIRE(world.hint(Vec3(0.0f), Vec3(1.0f, 0.0f, 0.0f), 1.0f) == std::nullopt);
    Vec3 centre(0.0f);
    for (const auto id : face.vertices) {
        centre += doors->vertices()[id];
    }
    centre /= static_cast<float>(face.vertices.size());
    const Vec3 normal = Vec3(static_cast<float>(face.normal[0]), static_cast<float>(face.normal[1]),
                             static_cast<float>(face.normal[2])) /
                        65536.0f;
    CHECK(world.hint(centre + (normal * 100.0f), -normal, 384.0f).has_value());
    CHECK(world.act(centre + (normal * 100.0f), -normal, 384.0f));
    CHECK(doors->moving());
    CHECK(world.update(0.5f));
}

TEST_CASE("game: every journey of rules/mm6.json arrives on the ground" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto journeys = mm6r::rules::loadJourneys(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(journeys.ok());
    World world(maps.value(), kTravel);
    // Each from where the last arrived: a journey does not depend on where
    // it sets out from, and a map loaded less is a second less.
    REQUIRE(world.enterAtStart("OutE3.Odm").ok());
    for (const auto& journey : journeys.value().list) {
        REQUIRE(world
                    .travel(journey.map, journey.days,
                            Placement{.position = journey.position, .yaw = journey.yaw})
                    .ok());
        // A second at rest: the party stands where it arrived, neither
        // falling nor pushed out of a wall; it may stand a little off a wall
        // beside it (23 units at White Cap: the radius of our party's body).
        for (int i = 0; i < 60; ++i) {
            REQUIRE(world.step({}, kMovement, 1.0f / 60.0f).ok());
        }
        CHECK_MESSAGE(world.mapFile() == journey.map, journey.house, " ", journey.map);
        CHECK_MESSAGE(world.body().onGround, journey.house, " ", journey.map);
        const Vec3 moved = world.party().position - journey.position;
        CHECK_MESSAGE(std::abs(moved.x) + std::abs(moved.y) < 32.0f, journey.house, " ", journey.map);
        CHECK_MESSAGE(std::abs(moved.z) < 64.0f, journey.house, " ", journey.map, " z ", moved.z);
    }
}

TEST_CASE("World puts what the party takes into the bags of its characters") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    mm6r::data::DlvChest chest;
    chest.items[0] = std::byte{1};
    chest.items[28] = std::byte{2};
    maps.indoorMap.state.chests = {chest};
    std::vector<std::byte> bytes;
    addRecord(bytes, 9, 0, EvtOp::OpenChest, {0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    for (auto& character : world.roster().characters) {
        character.items.resize(mm6r::rules::kItemSlots);
    }
    // Two small items; one as large as the chest's 9 x 9.
    world.setItemShapes([](std::int32_t number) {
        return number == 99 ? mm6r::rules::ItemShape{.columns = 9, .rows = 9} : mm6r::rules::ItemShape{};
    });
    world.select(2);
    world.runEvent(9);
    // The chest opens with its items laid out at random; each is taken by a
    // click, into the hand, then put away.
    const auto* opened = world.openedChest();
    REQUIRE(opened != nullptr);
    REQUIRE(opened->items.size() == 2);
    // Looked at where it lies: the item covering a cell, none on an empty one.
    auto* looked = world.chestItemAt(opened->items[1].cell);
    REQUIRE(looked != nullptr);
    CHECK(looked->number == opened->items[1].item.number);
    looked->flags |= mm6r::rules::kIdentified; // identified there
    CHECK((world.openedChest()->items[1].item.flags & mm6r::rules::kIdentified) != 0);
    for (std::size_t cell = 0; cell < 81; ++cell) {
        if (cell != opened->items[0].cell && cell != opened->items[1].cell) {
            CHECK(world.chestItemAt(cell) == nullptr);
            break;
        }
    }
    const auto first = world.takeFromChest(opened->items[0].cell);
    REQUIRE(first.has_value());
    world.putAway(first.value_or(mm6r::rules::CharacterItem{}));
    const auto second = world.takeFromChest(world.openedChest()->items[0].cell);
    REQUIRE(second.has_value());
    world.putAway(second.value_or(mm6r::rules::CharacterItem{}));
    CHECK(world.openedChest()->items.empty());
    // Put back from the hand: at the first cell it fits, row by row.
    REQUIRE(world.putIntoChest({.number = 5}));
    CHECK(world.openedChest()->items.at(0).cell == 0);
    REQUIRE(world.putIntoChest({.number = 6}));
    CHECK(world.openedChest()->items.at(1).cell == 1);
    CHECK_FALSE(world.putIntoChest({.number = 99})); // no room for it
    world.closeChest();
    CHECK(world.openedChest() == nullptr);
    CHECK(world.bag().empty());
    // Into the selected character's bag.
    std::set<std::int32_t> carried;
    for (const auto& item : world.roster().characters[2].items) {
        carried.insert(item.number);
    }
    CHECK(carried.contains(1));
    CHECK(carried.contains(2));
    CHECK(world.carries(1));
    CHECK(world.carries(2));
    CHECK_FALSE(world.carries(3));
}

TEST_CASE("World: a chest's random slot as the exe makes it, laid at random in its 9 x 9") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    maps.indoorMap.state.doors[0].textureDeltaU = {0};
    maps.indoorMap.state.doors[0].textureDeltaV = {0};
    mm6r::data::DlvChest chest;
    // Slot 0: a random slot of level 1 (-1); slot 1: item 7.
    const std::int32_t random = -1;
    std::memcpy(chest.items.data(), &random, sizeof(random));
    chest.items[28] = std::byte{7};
    maps.indoorMap.state.chests = {chest};
    std::vector<std::byte> bytes;
    addRecord(bytes, 9, 0, EvtOp::OpenChest, {0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    world.setChestRules(
        mm6r::rules::loadChestRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value());
    world.setTreasureGold(
        {.levels = {{.least = 50, .most = 100, .item = 197}, {.least = 100, .most = 200, .item = 197}}});
    REQUIRE(world.enter("d01.blv", {}).ok());
    // Made as the map loads, not as the chest opens: the map's state keeps
    // no random slot (read from the exe), so a save reloaded holds the same.
    {
        const auto files = world.exportMaps();
        REQUIRE(files.size() == 1);
        auto geometry = maps.indoorMap.geometry;
        geometry.doorCount = 1;
        geometry.doorDataSize = mm6r::test::dlvDoorDataSize(maps.indoorMap.state.doors);
        const auto parsed = mm6r::data::parseDlv(files[0].bytes, geometry, "d01.dlv");
        REQUIRE(parsed.ok());
        REQUIRE_FALSE(parsed.value().chests.empty());
        std::int32_t first = 0;
        std::memcpy(&first, parsed.value().chests[0].items.data(), sizeof(first));
        CHECK(first >= 0);
    }
    world.runEvent(9);
    const auto* opened = world.openedChest();
    REQUIRE(opened != nullptr);
    CHECK(opened->columns == 9);
    CHECK(opened->rows == 9);
    // Item 7 is there; the random slot made from nothing to five things, any
    // gold a pile of level 1 with its amount in `special`.
    bool seven = false;
    for (const auto& entry : opened->items) {
        CHECK(entry.cell < 81);
        if (entry.item.number == 7) {
            seven = true;
        } else if (entry.item.number == 197) {
            CHECK(entry.item.special >= 50);
            CHECK(entry.item.special <= 100);
        }
    }
    CHECK(seven);
    CHECK(opened->items.size() <= 6);
}

TEST_CASE("World: a map left keeps its doors and the places in its chests, and goes into a save so") {
    using mm6r::data::EvtOp;
    using mm6r::game::DoorState;
    FakeMaps maps;
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
    maps.indoorMap.state.doors[0].attributes = 1; // open as the map starts
    maps.indoorMap.state.doors[0].state = 2;
    maps.indoorMap.state.doors[0].textureDeltaU = {0};
    maps.indoorMap.state.doors[0].textureDeltaV = {0};
    mm6r::data::DlvChest chest;
    chest.flags = 1;
    chest.items[0] = std::byte{7};
    chest.items[28] = std::byte{8};
    chest.items[28 + 12] = std::byte{5}; // its special bonus
    maps.indoorMap.state.chests = {chest, chest};
    std::vector<std::byte> bytes;
    addRecord(bytes, 8, 0, EvtOp::SetDoorState, {3, 0});
    addRecord(bytes, 9, 0, EvtOp::OpenChest, {0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    world.setItemShapes([](std::int32_t number) {
        return std::optional(number == 7 ? mm6r::rules::ItemShape{.columns = 2, .rows = 2}
                                         : mm6r::rules::ItemShape{.columns = 1, .rows = 1});
    });
    REQUIRE(world.enter("d01.blv", {}).ok());
    REQUIRE(world.doors()->state(0) == DoorState::Open);
    world.runEvent(8);
    REQUIRE(world.step({}, kMovement, 0.5f).ok()); // 50 of its 150 closed
    world.runEvent(9);
    const auto before = world.openedChest()->items;
    REQUIRE(before.size() == 2);
    world.closeChest();

    const auto files = world.exportMaps();
    REQUIRE(files.size() == 1);
    CHECK(files[0].name == "d01.dlv");
    auto geometry = maps.indoorMap.geometry;
    geometry.doorCount = 1;
    geometry.doorDataSize = mm6r::test::dlvDoorDataSize(maps.indoorMap.state.doors);
    const auto parsed = mm6r::data::parseDlv(files[0].bytes, geometry, "d01.dlv");
    REQUIRE(parsed.ok());
    const auto& state = parsed.value();
    CHECK(mm6r::data::timesMapMade(state.header) == 1);
    CHECK(mm6r::data::mapMadeOn(state.header) == 1);
    CHECK(state.doors[0].attributes == 0); // else the exe would open it at each load
    CHECK(state.doors[0].state == 3);
    CHECK(state.doors[0].timeSinceTriggered == 64);
    CHECK(state.chests[0].flags == (1 | mm6r::data::DlvChest::kLaidOut));
    CHECK(state.chests[1].flags == 1);
    CHECK(mm6r::data::chestItem(state.chests[0], 1).special == 5);
    const auto first = before[0].cell;
    CHECK(state.chests[0].inventory[first] == 1);
    for (const auto other : {first + 1, first + 9, first + 10}) {
        CHECK(state.chests[0].inventory[other] == -1 - static_cast<int>(first));
    }
    CHECK(state.chests[0].inventory[before[1].cell] == 2);

    // Away and back, and in a world begun from the save.
    const auto checkBack = [&before](World& there) {
        REQUIRE(there.doors() != nullptr);
        CHECK(there.doors()->state(0) == DoorState::Closing);
        CHECK(there.doors()->vertices()[0].z == doctest::Approx(100.0f));
        there.runEvent(9);
        REQUIRE(there.openedChest() != nullptr);
        const auto& items = there.openedChest()->items;
        REQUIRE(items.size() == 2);
        for (const auto& entry : before) {
            const auto same = std::ranges::find(items, entry.cell, &World::OpenedChest::Entry::cell);
            REQUIRE(same != items.end());
            CHECK(same->item.number == entry.item.number);
        }
        // Taken, its slot is empty in a save.
        REQUIRE(there.takeFromChest(before[0].cell).has_value());
        CHECK(there.openedChest()->items.size() == 1);
        there.closeChest();
    };
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.exportMaps().size() == 2);
    REQUIRE(world.enter("d01.blv", {}).ok());
    checkBack(world);
    const auto later = mm6r::data::parseDlv(world.exportMaps().back().bytes, geometry, "d01.dlv");
    REQUIRE(later.ok());
    CHECK(mm6r::data::chestItem(later.value().chests[0], 0).number == 0);
    CHECK(later.value().chests[0].inventory[first] == 0);

    FakeMaps saved = maps;
    saved.indoorMap.state = state;
    World loaded(saved, kTravel);
    loaded.setItemShapes([](std::int32_t) { return std::nullopt; });
    REQUIRE(loaded.enter("d01.blv", {}).ok());
    checkBack(loaded);
}

TEST_CASE("World: a chest's slot of level 7 is an artifact none of the party carries") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    mm6r::data::DlvChest chest;
    const std::int32_t random = -7;
    std::memcpy(chest.items.data(), &random, sizeof(random));
    maps.indoorMap.state.chests = {chest};
    std::vector<std::byte> bytes;
    addRecord(bytes, 9, 0, EvtOp::OpenChest, {0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    world.setChestRules(
        mm6r::rules::loadChestRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value());
    world.setTreasureLevels([](std::string_view) { return 3; });
    world.setArtifacts({.level = 6, .chance = 5, .first = 400, .count = 2, .most = 2});
    // The party carries the first of the two artifacts as the map loads.
    world.roster().characters[0].items.push_back({.number = 400});
    REQUIRE(world.enter("d01.blv", {}).ok());
    world.runEvent(9);
    const auto* opened = world.openedChest();
    REQUIRE(opened != nullptr);
    REQUIRE(opened->items.size() == 1);
    CHECK(opened->items[0].item.number == 401);
}

TEST_CASE("World: a shop's goods are made once; buying and selling move the item and the gold") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    maps.houseTable = mm6r::data::HouseTable::parse(
        mm6r::data::TabTable::parse(
            "2D\r\n#\r\n1\t1\tWeapon Shop\tE3\t2\tKnife\tCaine\tBlacksmith\t0\t0\t0\t0"
            "\t1.5\tL1 Weap\tL1 Sword\t2\t\t\t\t\r\n",
            "2DEvents.txt")
            .value());
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "1\ta\tBlade\t50\tWeapon\tSword\t3d3\t0\r\n"
                                    "2\tb\tKnife\t20\tWeapon\tDagger\t2d2\t0\r\n",
                                    "ITEMS.TXT")
            .value());
    maps.bonusTables.random.items = {{.number = 1, .chance = {10, 0, 0, 0, 0, 0}},
                                     {.number = 2, .chance = {0, 10, 0, 0, 0, 0}}};
    std::vector<std::byte> bytes;
    addRecord(bytes, 9, 0, EvtOp::SpeakInHouse, {1, 0, 0, 0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {}});
    std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    std::stringstream text;
    text << file.rdbuf();
    const auto shops = mm6r::rules::parseShopRules(text.str(), "mm6.json").value();

    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    for (auto& character : world.roster().characters) {
        character.items.resize(mm6r::rules::kItemSlots);
    }
    world.setItemShapes([](std::int32_t) { return mm6r::rules::ItemShape{.columns = 1, .rows = 3}; });
    world.roster().gold = 100;
    world.runEvent(9);
    REQUIRE(world.house() != nullptr);
    REQUIRE(world.goods(shops).size() == 6);
    CHECK(world.goods(shops)[0].number == 1);

    using Stock = World::Stock;
    CHECK(world.buy(shops, Stock::Usual, 0, 75) == World::Bought::Done);
    CHECK(world.roster().gold == 25);
    CHECK(world.goods(shops).size() == 6); // kept, the place of the one bought empty
    CHECK(world.goods(shops)[0].number == 0);
    CHECK(world.roster().characters[0].inventory[0] == 1);
    CHECK(world.buy(shops, Stock::Usual, 0, 75) == World::Bought::NoItem);
    CHECK(world.buy(shops, Stock::Usual, 1, 75) == World::Bought::NoGold);
    // The Special goods are others, kept apart: the Knife Shoppe's are daggers of level 2 (the exe's).
    REQUIRE(world.goods(shops, Stock::Special).size() == 6);
    CHECK(world.goods(shops, Stock::Special)[0].number == 2);

    // A save keeps them, and another world takes them from it.
    mm6r::data::SavedParty saved;
    world.exportGoods(saved);
    constexpr std::size_t kFirst = mm6r::data::SavedParty::kShelf; // house 1
    CHECK(saved.restockAt[1] > 0);
    CHECK(saved.usualGoods[kFirst].number == 0); // bought
    CHECK(saved.usualGoods[kFirst + 1].number == 1);
    CHECK(saved.usualGoods[kFirst + 6].number == 0); // the shelf has six places
    CHECK(saved.specialGoods[kFirst].number == 2);
    saved.usualGoods[kFirst + 2].number = 2;
    World later(maps, kTravel);
    REQUIRE(later.enter("d01.blv", {}).ok());
    later.importGoods(saved);
    later.runEvent(9);
    REQUIRE(later.goods(shops).size() == 6);
    CHECK(later.goods(shops)[0].number == 0);
    CHECK(later.goods(shops)[1].number == 1);
    CHECK(later.goods(shops)[2].number == 2);
    CHECK(later.goods(shops, Stock::Special)[0].number == 2);

    // Identifying: the item the shop gave is known; one not known is told for gold.
    CHECK(world.identify(0, 10) == World::Identified::Known);
    // Broken, it is not identified, nor paid for: repaired first (W24).
    world.roster().characters[0].items[0].flags = mm6r::rules::kBroken;
    CHECK(world.identify(14, 10) == World::Identified::Broken);
    CHECK(world.roster().gold == 25);
    world.roster().characters[0].items[0].flags = 0;
    CHECK(world.identify(14, 30) == World::Identified::NoGold); // a cell the item covers
    CHECK(world.identify(14, 10) == World::Identified::Done);
    CHECK(world.roster().gold == 15);
    CHECK((world.roster().characters[0].items[0].flags & 1U) != 0);

    // Two days on (the third note of its row), the shop has made its goods anew.
    const auto bought = world.clock().ticks();
    world.clock().setTicks(
        bought + (2 * mm6r::game::GameClock::kTicksPerMinute * mm6r::game::GameClock::kMinutesPerDay) - 1);
    CHECK(world.goods(shops)[0].number == 0);
    world.clock().setTicks(
        bought + (2 * mm6r::game::GameClock::kTicksPerMinute * mm6r::game::GameClock::kMinutesPerDay));
    CHECK(world.goods(shops)[0].number == 1);
    CHECK(world.identify(5, 10) == World::Identified::NoItem);
    // Repairing: only what is broken.
    CHECK(world.repair(0, 5) == World::Repaired::Whole);
    world.roster().characters[0].items[0].flags |= mm6r::rules::kBroken;
    CHECK(world.repair(0, 20) == World::Repaired::NoGold);
    CHECK(world.repair(0, 5) == World::Repaired::Done);
    CHECK(world.roster().gold == 10);
    CHECK((world.roster().characters[0].items[0].flags & mm6r::rules::kBroken) == 0);
    world.roster().gold = 25;

    CHECK(world.sell(0, 14));
    CHECK(world.roster().gold == 39);
    CHECK_FALSE(world.carries(1));
    CHECK_FALSE(world.sell(0, 14)); // nothing there now
}

TEST_CASE("World sees the outdoor map about the party with every step") {
    FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.explored("oute3.odm") == nullptr);
    REQUIRE(world.step({}, mm6r::rules::Movement{}, 1.0f / 60.0f).ok());
    CHECK(world.explored("oute3.odm") == nullptr); // no rules, nothing seen
    world.setExploration({.cell = 512.0f,
                          .cells = 88,
                          .full = {.radiusSquared = 49, .from = -7, .to = 7},
                          .partial = {.radiusSquared = 100, .from = -10, .to = 9}});
    REQUIRE(world.step({}, mm6r::rules::Movement{}, 1.0f / 60.0f).ok());
    const auto* seen = world.explored("oute3.odm");
    REQUIRE(seen != nullptr);
    const auto at = mm6r::game::ExploredMap::cellOf(world.party().position,
                                                    {.cell = 512.0f, .cells = 88, .full = {}, .partial = {}});
    CHECK(seen->at(at.x, at.y) == mm6r::game::ExploredMap::Seen::Fully);
    world.setExplored("outd3.odm", mm6r::game::ExploredMap(88));
    CHECK(world.explored("outd3.odm") != nullptr);
}

TEST_CASE(
    "World: in the Hall of the Fire Lord the party slides down the volcano and drops through its pits to "
    "the chutes, never into the rock" *
    doctest::skip(!mm6r::test::hasData())) {
    // Sector 1 of d04: the volcano's top at z -736, its slope (63 degrees, a
    // floor of the sector's list) down to -1248, where a rim 32 wide rings
    // eight pits. Each pit drops through an open bottom at -1760 onto a chute
    // down to the passages at -2272; under the rim is rock.
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto movement = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6").value().movement;
    World world(maps.value(), kTravel);
    REQUIRE(world.enter("d04.blv", {}).ok());
    const auto run = [&](Vec3 start, float yaw, bool running, int walkSteps) {
        world.placeParty({.position = start, .yaw = yaw});
        world.leap(0.0f);
        float lowest = start.z;
        for (int i = 0; i < walkSteps + 240; ++i) {
            const bool walking = i < walkSteps;
            REQUIRE(world
                        .step({.forward = walking ? 1.0f : 0.0f, .run = running && walking}, movement,
                              1.0f / 60.0f)
                        .ok());
            lowest = std::min(lowest, world.party().position.z);
        }
        return lowest;
    };
    const float kPi = std::numbers::pi_v<float>;
    // Off the top every way.
    for (int way = 0; way < 8; ++way) {
        const float lowest = run({0.0f, 0.0f, -735.0f}, static_cast<float>(way) * kPi / 4.0f, false, 180);
        INFO("way " << way);
        CHECK(lowest > -2290.0f);
        const Vec3 end = world.party().position;
        CHECK(world.collider().floorUnder(end, end.z + 2.0f).value_or(-1e6f) ==
              doctest::Approx(end.z).epsilon(0.01));
    }
    // From the rim, where the party stood in the play test (by the north-west
    // pit), and from the middle of each straight piece of the rim.
    const std::array<Vec3, 5> rims{Vec3{-328.0f, 328.0f, -1247.0f}, Vec3{400.0f, 0.0f, -1247.0f},
                                   Vec3{0.0f, 400.0f, -1247.0f}, Vec3{-400.0f, 0.0f, -1247.0f},
                                   Vec3{0.0f, -400.0f, -1247.0f}};
    for (const Vec3 rim : rims) {
        for (int way = 0; way < 8; ++way) {
            for (const bool running : {false, true}) {
                const float lowest = run(rim, static_cast<float>(way) * kPi / 4.0f, running, 90);
                INFO("rim " << rim.x << "," << rim.y << " way " << way << " running " << running);
                CHECK(lowest > -2290.0f);
            }
        }
    }
}

TEST_CASE("World: the party walks up the 53-degree ramp of the Abandoned Temple through its door, and back" *
          doctest::skip(!mm6r::test::hasData())) {
    // Door 0 of d02: a sliding leaf in a frame from y 7462 to 7511, its sill
    // 16 over the top of the ramp, 189 under the lintel.
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto movement = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6").value().movement;
    for (const float way : {1.0f, -1.0f}) {
        World world(maps.value(), kTravel);
        const Vec3 start(3328.0f, way > 0.0f ? 7162.0f : 7811.0f, way > 0.0f ? -940.0f : -890.0f);
        REQUIRE(
            world.enter("d02.blv", {.position = start, .yaw = way * std::numbers::pi_v<float> / 2.0f}).ok());
        for (int i = 0; i < 30; ++i) {
            REQUIRE(world.step({}, movement, 1.0f / 60.0f).ok());
        }
        const bool opened =
            world.actNearest({.eye = world.party().position + Vec3(0.0f, 0.0f, movement.eyeHeight),
                              .forward = {0.0f, way, 0.0f}},
                             movement.reach);
        CHECK(opened);
        for (int i = 0; i < 300; ++i) { // the door opens
            REQUIRE(world.step({}, movement, 1.0f / 60.0f).ok());
        }
        for (int i = 0; i < 150; ++i) {
            REQUIRE(world.step({.forward = 1.0f}, movement, 1.0f / 60.0f).ok());
        }
        const Vec3 end = world.party().position;
        CHECK(end.x == doctest::Approx(3328.0f).epsilon(0.01)); // not thrown aside
        CHECK((way > 0.0f ? end.y > 7600.0f : end.y < 7300.0f));
    }
}

TEST_CASE("World: indoors an outline is seen once one of its faces is on screen, of faces not invisible" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enterAtStart("d02.blv").ok());
    CHECK(world.seenOutlines("d02.blv") == nullptr);
    const auto& geometry = world.indoor()->geometry;
    REQUIRE_FALSE(geometry.outlines.empty());
    std::optional<std::size_t> plain;
    std::optional<std::size_t> veiled;
    for (std::size_t i = 0; i < geometry.outlines.size(); ++i) {
        const auto& outline = geometry.outlines[i];
        const bool invisible =
            geometry.faces[outline.face1].invisible() || geometry.faces[outline.face2].invisible();
        (invisible ? veiled : plain) = (invisible ? veiled : plain).value_or(i);
    }
    REQUIRE(plain);
    REQUIRE(veiled);
    std::vector<bool> onScreen(geometry.faces.size(), false);
    world.seeFaces(onScreen);
    CHECK(world.seenOutlines("d02.blv") == nullptr); // nothing on screen, nothing seen
    onScreen[geometry.outlines[*plain].face2] = true;
    onScreen[geometry.outlines[*veiled].face1] = true;
    onScreen[geometry.outlines[*veiled].face2] = true;
    world.seeFaces(onScreen);
    const auto* seen = world.seenOutlines("d02.blv");
    REQUIRE(seen != nullptr);
    REQUIRE(seen->size() == geometry.outlines.size());
    CHECK((*seen)[*plain]);
    CHECK_FALSE((*seen)[*veiled]);
    // Seen it stays.
    world.seeFaces(std::vector<bool>(geometry.faces.size(), false));
    CHECK((*world.seenOutlines("d02.blv"))[*plain]);
    world.setSeenOutlines("d03.blv", {true});
    CHECK(world.seenOutlines("d03.blv") != nullptr);
}

TEST_CASE("World names every building under a place of the map, and the houses the party has been in") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    FakeMaps maps;
    // A tavern (event 6) and a house over it (event 7), both standing at 0, 0.
    const auto building = [](std::int32_t top, std::int16_t event) {
        mm6r::data::OdmModel model;
        model.vertices = {{0, -100, top - 100}, {0, 100, top - 100}, {0, 100, top}, {0, -100, top}};
        mm6r::data::OdmFace door;
        door.vertices = {0, 1, 2, 3};
        door.normal = {65536, 0, 0};
        door.attributes = mm6r::data::OdmFace::kClickable;
        door.event = event;
        model.faces = {door};
        return model;
    };
    // The house's sign, a small model of its own 500 units west, clicked as its door.
    auto sign = building(300, 7);
    for (auto& vertex : sign.vertices) {
        vertex = {vertex[0] - 500, vertex[1] / 10, vertex[2]};
    }
    maps.models = {building(100, 6), sign, building(300, 7)};
    // The house's model holds another building apart, 1000 units east.
    auto& house = maps.models[2];
    house.vertices.insert(house.vertices.end(),
                          {{1000, -50, 0}, {1000, 50, 0}, {1100, 50, 0}, {1100, -50, 0}});
    mm6r::data::OdmFace wall;
    wall.vertices = {4, 5, 6, 7};
    wall.normal = {0, 0, 65536};
    house.faces.push_back(wall);
    maps.houseTable = mm6r::data::HouseTable::parse(
        mm6r::data::TabTable::parse("92\t92\tTavern\tE3\t1\tThe Inn\tAndover\tKeeper\r\n"
                                    "93\t93\tHouse R1\tE3\t1\tHome\t\t\r\n"
                                    "94\t94\tTemple\t\"D2,E3\"\t1\tHealing\t\t\r\n",
                                    "2DEvents.txt")
            .value());
    std::vector<std::byte> bytes;
    addRecord(bytes, 6, 0, EvtOp::SpeakInHouse, {92, 0, 0, 0});
    addRecord(bytes, 7, 0, EvtOp::SpeakInHouse, {93, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {}});
    // Topic 1 gives quest 90; topic 2 only talks; topic 3 asks about quest 90
    // (under way once given); topic 4 thanks for quest 91, done.
    constexpr int kBits = static_cast<int>(EvtVariable::QuestBits);
    std::vector<std::byte> talk;
    addRecord(talk, 1, 0, EvtOp::Add, {kBits, 90, 0, 0, 0});
    addRecord(talk, 2, 0, EvtOp::ShowMessage, {0, 0, 0, 0});
    addRecord(talk, 3, 0, EvtOp::Compare, {kBits, 90, 0, 0, 0, 2});
    addRecord(talk, 3, 1, EvtOp::Exit, {0});
    addRecord(talk, 3, 2, EvtOp::ShowMessage, {0, 0, 0, 0});
    addRecord(talk, 4, 0, EvtOp::Compare, {kBits, 91, 0, 0, 0, 2});
    addRecord(talk, 4, 1, EvtOp::Add, {kBits, 91, 0, 0, 0});
    addRecord(talk, 4, 2, EvtOp::ShowMessage, {0, 0, 0, 0});
    // Topic 5 buys item 465 for 1000 gold.
    constexpr int kInventory = static_cast<int>(EvtVariable::Inventory);
    constexpr int kGold = static_cast<int>(EvtVariable::Gold);
    addRecord(talk, 5, 0, EvtOp::Compare, {kInventory, 0xD1, 1, 0, 0, 2});
    addRecord(talk, 5, 1, EvtOp::Exit, {0});
    addRecord(talk, 5, 2, EvtOp::Subtract, {kInventory, 0xD1, 1, 0, 0});
    addRecord(talk, 5, 3, EvtOp::Add, {kGold, 0xE8, 3, 0, 0});
    // Topic 6 the same, but it ends a quest: experience too.
    addRecord(talk, 6, 0, EvtOp::Subtract, {kInventory, 0xD1, 1, 0, 0});
    addRecord(talk, 6, 1, EvtOp::Add, {kGold, 0xE8, 3, 0, 0});
    addRecord(talk, 6, 2, EvtOp::Add, {static_cast<int>(EvtVariable::Experience), 0xE8, 3, 0, 0});
    maps.talkScript = {.events = mm6r::data::EvtScript::parse(talk, "global.evt").value(), .strings = {""}};
    maps.questTable = mm6r::data::NumberedText::parse(
        mm6r::data::TabTable::parse("90\tBring the letter.\r\n91\t\r\n", "Quests.txt").value());
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    const auto both = world.buildingsAt({0.0f, 0.0f});
    REQUIRE(both.size() == 2);
    CHECK(both[0].hint == "The Inn");
    CHECK(both[0].house == 92U);
    CHECK(both[1].hint == "Home");
    CHECK(both[1].house == 93U);
    // Each house once, at the middle of the footprint of its door's part of
    // the model, not of the building apart.
    const auto places = world.buildingPlaces();
    REQUIRE(places.size() == 2);
    CHECK(places[0].house.value_or(0) == 92U);
    CHECK(places[1].house.value_or(0) == 93U);
    CHECK(places[1].middle.x == doctest::Approx(0.0f));
    CHECK(places[1].middle.y == doctest::Approx(0.0f));
    CHECK(places[1].radius == doctest::Approx(100.0f));
    CHECK_FALSE(world.visited(93));
    world.runEvent(7);
    REQUIRE(world.house() != nullptr);
    world.leaveHouse();
    CHECK(world.visited(93));
    CHECK(world.visitedPlaces() == std::set<World::VisitedPlace>{{"oute3.odm", 93}});
    // Not the house of that number on another map.
    REQUIRE(world.enter("outd2.odm", {}).ok());
    CHECK_FALSE(world.visited(93));
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.visited(93));
    // Of an older save, by number alone: on any map, but for one on several.
    world.setVisitedHouses({92, 94});
    CHECK(world.visitedHouses() == std::set<std::uint32_t>{92});
    REQUIRE(world.enter("outd2.odm", {}).ok());
    CHECK(world.visited(92));
    CHECK_FALSE(world.visited(94));
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.questTopic(1));       // gives a quest
    CHECK_FALSE(world.questTopic(2)); // talk
    CHECK(world.buyerTopic(5));
    CHECK_FALSE(world.buyerTopic(1));
    CHECK_FALSE(world.buyerTopic(2));
    CHECK_FALSE(world.buyerTopic(6));
    CHECK_FALSE(world.questTopic(3)); // asks about a quest not given
    world.setQuestBits({90, 91});
    CHECK(world.questTopic(3));       // a quest under way
    CHECK_FALSE(world.questTopic(4)); // done: only thanks
}

TEST_CASE(
    "game: the place of the Tomb of Ethric the Mad leads to its dungeon, its entrance a house's picture" *
    doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enter("outc2.odm", {}).ok());
    // Its door's event moves into d14.blv, then speaks in a house.
    const auto& places = world.buildingPlaces();
    const auto tomb = std::ranges::find_if(places, [](const World::BuildingPlace& place) {
        std::string lower = place.map;
        std::ranges::transform(lower, lower.begin(), [](char c) {
            return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        });
        return lower == "d14.blv";
    });
    REQUIRE(tomb != places.end());
    CHECK(tomb->house.has_value());
}

TEST_CASE("game: with GrayFace's patch, Silver Cove's two alike buildings lead to two houses, each its own" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enter("outd1.odm", {}).ok());
    // The stock map has the door of house 406 on both and none to house 405
    // (the patch's "Duplicated house"); the test's copy has the patch.
    const auto& places = world.buildingPlaces();
    const auto of = [&places](std::uint32_t house) {
        return std::ranges::count_if(
            places, [house](const World::BuildingPlace& place) { return place.house == house; });
    };
    CHECK(of(405) == 1);
    CHECK(of(406) == 1);
}

TEST_CASE("game: a door whose event names two houses under one step leads to the first" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    world.clock().setTime(0, 12.0f);
    REQUIRE(world.enter("outa2.odm", {}).ok());
    world.runEvent(65); // houses 226 and 227
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->number == 226);
    REQUIRE(world.enter("outc3.odm", {}).ok());
    world.runEvent(68); // houses 352 and 353
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->number == 352);
    REQUIRE(world.enter("outd3.odm", {}).ok());
    world.runEvent(71); // houses 427 and 432
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->number == 427);
}

TEST_CASE("game: the topics of New Sorpigal's tavern about quests, for a party just started" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enterAtStart("oute3.odm").ok());
    world.setQuestBits({81}); // Show Sulman's letter to Andover Potbello
    const auto topicNamed = [&](std::string_view person, std::string_view title) -> std::uint32_t {
        for (const auto& npc : maps.value().npcs().npcs()) {
            if (npc.name == person) {
                for (const auto topic : world.topicsOf(npc)) {
                    if (topic != 0 && world.topic(topic) == title) {
                        return topic;
                    }
                }
            }
        }
        return 0;
    };
    const auto letter = topicNamed("Andover Potbello", "The Letter");
    const auto moon = topicNamed("Maria", "The Howling Moon");
    REQUIRE(letter != 0);
    REQUIRE(moon != 0);
    MESSAGE("The Letter ", letter, ": ", world.questTopic(letter), "; The Howling Moon ", moon, ": ",
            world.questTopic(moon));
    CHECK(world.questTopic(letter));
    CHECK_FALSE(world.questTopic(moon));
    // The letter shown: its bit off, the next (Bring it to Wilbur Humphrey) on.
    world.setQuestBits({82});
    CHECK_FALSE(world.questTopic(letter));
}

TEST_CASE("World names every house of a building, a tavern under two houses") {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    // One model: a wall, the tavern's door (event 6) and a house's (event 7),
    // twice each; a crate beside it.
    const auto face = [](std::int16_t event) {
        mm6r::data::OdmFace f;
        f.vertices = {0, 1, 2, 3};
        f.normal = {0, 0, 65536};
        f.attributes = event > 0 ? mm6r::data::OdmFace::kClickable : 0;
        f.event = event;
        return f;
    };
    mm6r::data::OdmModel inn;
    inn.vertices = {{-1000, -100, 0}, {-200, -100, 0}, {-200, 100, 200}, {-1000, 100, 200}};
    inn.faces = {face(0), face(6), face(7), face(6), face(7)};
    mm6r::data::OdmModel crate;
    crate.vertices = {{-1100, -100, 0}, {-1050, -100, 0}, {-1050, 100, 50}, {-1100, 100, 50}};
    crate.faces = {face(8)};
    maps.models = {inn, crate};
    maps.houseTable = mm6r::data::HouseTable::parse(
        mm6r::data::TabTable::parse("92\t92\tTavern\tE3\t1\tThe Inn\tAndover\tKeeper\r\n"
                                    "93\t93\tHouse R1\tE3\t1\tHome\t\t\r\n",
                                    "2DEvents.txt")
            .value());
    std::vector<std::byte> bytes;
    addRecord(bytes, 6, 0, EvtOp::SpeakInHouse, {92, 0, 0, 0});
    addRecord(bytes, 7, 0, EvtOp::SpeakInHouse, {93, 0, 0, 0});
    addRecord(bytes, 8, 0, EvtOp::Hint, {0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {"Crate"}});
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    const auto here = world.buildingsAt({-600.0f, 0.0f});
    REQUIRE(here.size() == 2);
    CHECK(here[0].hint == "The Inn");
    CHECK(here[1].hint == "Home");
    const auto crateHere = world.buildingsAt({-1075.0f, 0.0f});
    REQUIRE(crateHere.size() == 1);
    CHECK(crateHere[0].hint == "Crate");
}

TEST_CASE("World shows a dungeon's entrance before the party goes through it") {
    auto maps = roomWithMove(moveArgs(-1000, 2000, 30, 1024, "OutE3.Odm", 172));
    maps.houseTable = mm6r::data::HouseTable::parse(
        mm6r::data::TabTable::parse("172\t2\tDungeon Ent\tE3\t103\tAbandoned Temple\t\t\t\t\t\t\t\t\t\t\t\t\t"
                                    "\t\tDungeon\t17\t\tEnter\r\n",
                                    "2DEvents.txt")
            .value());
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->name == "Abandoned Temple");
    CHECK(world.house()->icon == "Dungeon");
    CHECK(world.house()->enter == "Enter");
    CHECK(world.atEntrance());
    CHECK(world.mapFile() == "d01.blv"); // not yet through
    world.leaveHouse();                  // turned back
    CHECK_FALSE(world.atEntrance());
    CHECK(world.mapFile() == "d01.blv");

    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    REQUIRE(world.goThrough().ok());
    CHECK(world.house() == nullptr);
    CHECK(world.mapFile() == "oute3.odm");
    CHECK(world.party().position.x == doctest::Approx(-1000.0f));
}

TEST_CASE("World asks before the party leaves a dungeon") {
    const auto maps = roomWithMove(moveArgs(-1000, 2000, 30, 1024, "OutE3.Odm", 0, 6));
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(world.leaving());
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->number == World::kWayOut);
    CHECK(world.mapFile() == "d01.blv");
    world.leaveHouse(); // stays
    CHECK_FALSE(world.leaving());
    CHECK(world.house() == nullptr);

    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    REQUIRE(world.goThrough().ok());
    CHECK(world.mapFile() == "oute3.odm");
    CHECK(world.house() == nullptr);
}

TEST_CASE("World asks before the party leaves a dungeon whatever dialog its move names") {
    // Goblinwatch's way out names dialog 8, the others 6.
    const auto maps = roomWithMove(moveArgs(-1000, 2000, 30, 1024, "OutE3.Odm", 0, 8));
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(world.leaving());
    CHECK(world.passageDialog() == 8); // the picture of its panel
    CHECK(world.mapFile() == "d01.blv");
    REQUIRE(world.goThrough().ok());
    CHECK(world.passageDialog() == 0);
}

TEST_CASE("game: the way out of Goblinwatch is asked first" * doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    REQUIRE(world.enterAtStart("d01.blv").ok());
    world.runEvent(51);
    CHECK(world.leaving());
    CHECK(world.passageDialog() == 8); // Outside, measured
    REQUIRE(world.goThrough().ok());
    CHECK(world.mapFile() == "oute3.odm");
}

TEST_CASE("World asks of a move naming a dialog anywhere, and its event goes on after it on the same map") {
    // Indoors to another dungeon (the Sewer and t6, dialog 5): asked too (the exe's).
    const auto maps = roomWithMove(moveArgs(-1000, 2000, 30, 1024, "t6.blv", 0, 5));
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    REQUIRE(world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f));
    CHECK(world.leaving());
    CHECK(world.passageTarget() == "t6.blv");
    CHECK_FALSE(world.passageEnters().has_value());
    // A cave the rules say is entered without an entrance is gone into, telling its row.
    world.setEnteredWithout({{"t6.blv", 2}});
    CHECK(world.passageEnters() == 2U);
}

TEST_CASE("World::hire takes two hirelings, the exe's places; one hired is no longer in a house") {
    const FakeMaps maps;
    World world(maps, kTravel);
    CHECK(world.hire({.name = "Erin", .picture = 117, .profession = 6, .npc = 0}));
    CHECK(world.hire({.name = "Noah White", .picture = 11, .profession = 14, .npc = 30}));
    CHECK_FALSE(world.hire({.name = "Third", .picture = 1, .profession = 1, .npc = 0})); // full
    mm6r::data::Npc noah;
    noah.number = 30;
    noah.name = "Noah White";
    CHECK(world.isHired(noah));
    mm6r::data::Npc erin;
    erin.number = 99;
    erin.name = "Erin"; // a save keeps no number: by the name, as the exe
    CHECK(world.isHired(erin));
    world.talkToHireling(1);
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->number == World::kHirelingTalk);
    CHECK(world.house()->name == "Noah White");
    world.dismiss(1); // dismissed while talked to: the talk ends
    CHECK(world.house() == nullptr);
    CHECK_FALSE(world.isHired(noah));
    CHECK(world.hire({.name = "Third", .picture = 1, .profession = 1, .npc = 0}));
}

TEST_CASE("World: one hired and one dismissed have their entries in the log") {
    const FakeMaps maps;
    World world(maps, kTravel);
    world.roster().gold = 300;
    world.logAction(mm6r::game::Action::Joined);
    REQUIRE(world.hire({.name = "Erin", .picture = 117, .profession = 6, .npc = 30}, 100));
    CHECK(lastLogged(world) == "hire");
    CHECK(world.roster().gold == 200);
    CHECK(world.actionLog().entries().back().changes.at("gold") == 200);
    world.dismiss(0);
    CHECK(lastLogged(world) == "dismiss");
    // No one there: no fact.
    const auto entries = world.actionLog().entries().size();
    world.dismiss(0);
    CHECK(world.actionLog().entries().size() == entries);
}

TEST_CASE("World: the people of the street are talked to on a click, and one hired leaves the map") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    mm6r::data::DlvMonster peasant;
    peasant.kind = 121;
    peasant.radius = 40;
    peasant.height = 150;
    peasant.position = {200, 0, 0};
    mm6r::data::DlvMonster guard = peasant;
    guard.kind = 7;
    guard.position = {200, 300, 0};
    maps.indoorMap.state.monsters = {peasant, guard};
    World world(maps, kTravel);
    world.setStreetMaker([](std::uint8_t kind, std::mt19937&) -> std::optional<World::StreetPerson> {
        if (kind != 121) {
            return std::nullopt;
        }
        World::StreetPerson ann;
        ann.person = {.name = "Ann", .picture = 5, .profession = 14, .npc = 0};
        ann.sex = 1;
        return ann;
    });
    REQUIRE(world.enter("d01.blv", {}).ok());
    REQUIRE(world.streetPerson(0) != nullptr);
    CHECK(world.pointed({0.0f, 0.0f, 100.0f}, {1.0f, 0.0f, 0.0f}, 384.0f).monster); // its sprite says what
    CHECK(world.streetPerson(1) == nullptr); // a guard is no one of the street
    const Vec3 eye(0.0f, 0.0f, 100.0f);
    CHECK(world.act(eye, {1.0f, 0.0f, 0.0f}, 384.0f));
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->number == World::kStreetTalk);
    CHECK(world.house()->name == "Ann");
    REQUIRE(world.streetTalked() != nullptr);
    const auto changes = world.monsterChanges();
    CHECK(world.hireStreetTalked());
    CHECK(world.house() == nullptr);
    const auto& ann = world.roster().hirelings[0];
    CHECK((ann.has_value() && ann->name == "Ann"));
    CHECK(world.goneMonsters().contains(0));
    CHECK(world.monsterChanges() != changes);
    CHECK_FALSE(world.act(eye, {1.0f, 0.0f, 0.0f}, 384.0f)); // gone: nothing there
}

namespace {

mm6r::rules::RestRules mm6Rest() {
    auto rules = mm6r::rules::loadRestRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

} // namespace

TEST_CASE("World counts the days without rest at 3:00 and weakens the party") {
    FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    world.setRestRules(mm6Rest());
    world.roster().food = 5;
    world.wait(2ULL * 60); // 2:00: not yet
    CHECK(world.roster().daysWithoutRest == 0);
    world.wait(60); // 3:00: the first day
    CHECK(world.roster().daysWithoutRest == 1);
    CHECK(world.roster().characters[0].conditions[1] == 0);
    world.wait(24ULL * 60); // the second: weak, a food eaten
    CHECK(world.roster().daysWithoutRest == 2);
    CHECK(world.roster().characters[0].conditions[1] != 0);
    CHECK(world.roster().food == 4);
}

TEST_CASE("World: a hireling who acted may act again from 3:00, after a journey too") {
    FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    world.setRestRules(mm6Rest());
    REQUIRE(world.hire({.name = "Erin", .picture = 117, .profession = 10, .npc = 0}));
    const auto mark = [&world] {
        if (auto& place = world.roster().hirelings[0]; place) {
            place->acted = true;
        }
    };
    const auto acted = [&world] {
        const auto& place = world.roster().hirelings[0];
        return place && place->acted;
    };
    mark();
    world.wait(2ULL * 60); // 2:00: not yet
    CHECK(acted());
    world.wait(60); // 3:00
    CHECK_FALSE(acted());
    mark();
    REQUIRE(world.travel("d01.blv", 2, mm6r::game::Placement{}).ok());
    CHECK_FALSE(acted());
}

TEST_CASE("World: a dungeon is cleared when it had hostile monsters and every one is dead") {
    const auto cleared = [](std::vector<std::pair<std::uint8_t, std::int16_t>> monsters) {
        FakeMaps maps;
        for (const auto& [hostility, hitPoints] : monsters) {
            mm6r::data::DlvMonster monster;
            monster.position = {2000, 0, 0};
            monster.hostility = hostility;
            monster.hitPoints = hitPoints;
            maps.indoorMap.state.monsters.push_back(monster);
        }
        World world(maps, kTravel);
        REQUIRE(world.enter("d01.blv", {}).ok());
        return world.cleared("D01.blv") && !world.cleared("d02.blv");
    };
    CHECK(cleared({{4, 0}, {1, 0}, {0, 10}})); // the peaceful one alive does not count
    CHECK_FALSE(cleared({{4, 0}, {1, 10}}));
    CHECK_FALSE(cleared({{0, 10}})); // none hostile: nothing to clear
    CHECK_FALSE(cleared({}));
}

TEST_CASE("World: a dungeon cleared in a loaded save is cleared before the party comes to it") {
    const auto cleared = [](std::int16_t hitPoints, std::uint32_t madeOn) {
        FakeMaps maps;
        mm6r::data::DlvMonster monster;
        monster.position = {2000, 0, 0};
        monster.hostility = 4;
        monster.hitPoints = hitPoints;
        maps.indoorMap.state.monsters.push_back(monster);
        mm6r::data::putMapMade(maps.indoorMap.state.header, 1, madeOn); // as the save keeps it
        World world(maps, kTravel);
        world.setRefillDays([](std::string_view) { return std::optional(30); });
        REQUIRE(world.enter("oute3.odm", {}).ok()); // the party outdoors
        return world.cleared("d01.blv");
    };
    CHECK(cleared(0, 1));
    CHECK_FALSE(cleared(10, 1)); // one alive
    CHECK_FALSE(cleared(0, 0));  // not visited in the save
}

TEST_CASE("World finds hostile monsters near the party, by the exe's length") {
    FakeMaps maps;
    mm6r::data::DlvMonster monster;
    monster.position = {2000, 0, 0};
    monster.hostility = 1;
    monster.hitPoints = 10; // alive
    maps.indoorMap.state.monsters = {monster};
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK_FALSE(world.hostileNear()); // no rules: never
    world.setRestRules(mm6Rest());
    world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    CHECK(world.hostileNear()); // 2000 < 2560 indoors
    world.placeParty({.position = {-600.0f, 0.0f, 0.0f}});
    CHECK_FALSE(world.hostileNear()); // 2600
    world.placeParty({.position = {0.0f, 1600.0f, 0.0f}});
    CHECK(world.hostileNear()); // 2000 + 1600 x 11 / 32 = 2550
    world.placeParty({.position = {0.0f, 1700.0f, 0.0f}});
    CHECK_FALSE(world.hostileNear()); // 2000 + 584 = 2584
}

TEST_CASE("World: a yell makes those near that are not hostile run from the party") {
    FakeMaps maps;
    const auto list =
        mm6r::data::MonsterList::parse(mm6r::test::monsterList({{.name = "ImpA", .standing = ""}}));
    REQUIRE(list.ok());
    const auto table = mm6r::data::TabTable::parse("1\tImpA\tImp\t1\t11\r\n", "MONSTERS.TXT");
    REQUIRE(table.ok());
    const auto kinds = mm6r::data::MonsterTable::parse(table.value());
    const auto one = [](std::int16_t x, std::uint8_t hostility) {
        mm6r::data::DlvMonster monster;
        monster.kind = 1;
        monster.hitPoints = 11;
        monster.hostility = hostility;
        monster.position = {x, 0, 0};
        return monster;
    };
    // A map of a save: near, near and hostile, far.
    maps.savedLand.header.at(4) = std::byte{1};
    maps.savedLand.monsters = {one(400, 0), one(400, 4), one(600, 0)};
    World world(maps, kTravel);
    world.setMonsterSpawn({.rules = {},
                           .mapOf = [](std::string_view) { return nullptr; },
                           .kinds = &kinds,
                           .list = &list.value(),
                           .sectorOf = {}});
    mm6r::rules::MonsterActRules acts;
    acts.hostile = 4;
    acts.yellReach = 512;
    acts.fleeMost = 256;
    acts.fleeTurn = 512;
    acts.fleeTurnSpread = 1024;
    world.setMonsterActs(acts, [](std::uint16_t, mm6r::data::MonsterPose) { return 0; });
    REQUIRE(world.enter("oute3.odm", {}).ok());
    REQUIRE(world.monsterActs().size() == 3);

    world.yell();
    using mm6r::game::MonsterState;
    CHECK(world.monsterActs()[0].state == MonsterState::Fleeing);
    CHECK(world.monsterActs()[1].state != MonsterState::Fleeing);
    CHECK(world.monsterActs()[2].state != MonsterState::Fleeing);
    // Away from the party, to the west of it: east, a quarter of a turn about.
    const int way = world.monsters()[0].yaw;
    CHECK((way <= 512 || way >= 1536));
}

TEST_CASE("World moves the monsters' actions on, turning them to the party as they stand or fidget") {
    FakeMaps maps;
    // Index 4: one monster, the first's variant A.
    maps.outdoorSpawns = {{.position = {1000, 0, 0}, .radius = 0, .kind = 1, .index = 4, .attributes = 0}};
    const auto list =
        mm6r::data::MonsterList::parse(mm6r::test::monsterList({{.name = "ImpA", .standing = ""}}));
    REQUIRE(list.ok());
    const auto table = mm6r::data::TabTable::parse("1\tImpA\tImp\t1\t11\r\n", "MONSTERS.TXT");
    REQUIRE(table.ok());
    const auto kinds = mm6r::data::MonsterTable::parse(table.value());
    mm6r::data::MapStats::Map row;
    row.monsters[0] = {.percent = 100, .picture = "Imp", .difficulty = 1, .least = 1, .most = 1};
    mm6r::rules::SpawnRules spawn;
    spawn.fixedFrom = 4;
    spawn.letters = "ABC";
    spawn.variants = {{100, 0}};
    spawn.angleUnits = 2048;
    spawn.most = 500;
    World world(maps, kTravel);
    world.setMonsterSpawn({.rules = spawn,
                           .mapOf = [&row](std::string_view) { return &row; },
                           .kinds = &kinds,
                           .list = &list.value(),
                           .sectorOf = {}});
    std::vector<std::uint16_t> asked;
    world.setMonsterActs({.stand = 256, .fidgetPercent = 50, .walkOffset = 32},
                         [&asked](std::uint16_t kind, mm6r::data::MonsterPose pose) {
                             asked.push_back(kind);
                             return pose == mm6r::data::MonsterPose::Fidget ? 64 : 0;
                         });
    REQUIRE(world.enter("oute3.odm", {}).ok());
    REQUIRE(world.monsters().size() == 1);
    REQUIRE(world.monsterActs().size() == 1);
    CHECK(world.monsters()[0].yaw == 0);

    // The first step begins an action, turned to the party to the west.
    REQUIRE(world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK(world.monsters()[0].yaw == 1024);
    CHECK(world.monsterTicks() == 1);
    const auto first = world.monsterActs()[0].state;
    CHECK((first == mm6r::game::MonsterState::Standing || first == mm6r::game::MonsterState::Fidgeting));
    // Twenty seconds: stands of two seconds and fidgets of half a second, each
    // fidget's length asked for the monster's kind.
    for (int i = 0; i < 20 * 128; ++i) {
        REQUIRE(world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(world.monsterTicks() == 20 * 128 + 1);
    CHECK_FALSE(asked.empty());
    CHECK(std::ranges::all_of(asked, [](std::uint16_t kind) { return kind == 1; }));
    CHECK(world.monsterActs()[0].ticks < 256);
}

namespace {

const mm6r::rules::Ruleset& mm6Ruleset() {
    static const auto rules = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6").value();
    return rules;
}

// dobjlist.bin with an arrow (500), a fire missile (520) and its burst
// (521), a meteor (1080, that falls) and its burst (1081), and Ice Blast
// (3090), its pieces (3092) and their burst (3091), as the original has
// them; a short-lived bolt (1030) and its burst (1031); a rock (4070).
mm6r::data::ObjectList missileKinds() {
    struct Kind {
        std::uint16_t id;
        std::uint16_t lifetime;
        std::uint16_t speed;
        std::uint16_t flags = 0x20; // does not fall
    };
    constexpr std::array kKinds{Kind{500, 768, 6000},  Kind{520, 768, 6000},        Kind{521, 96, 0},
                                Kind{800, 48, 0},      Kind{1080, 768, 1000, 0x50}, Kind{1081, 48, 0},
                                Kind{3090, 768, 1000}, Kind{3091, 48, 0},           Kind{3092, 768, 1000},
                                Kind{1030, 64, 1000},  Kind{1031, 48, 0},           Kind{4070, 256, 0}};
    std::vector<std::byte> bytes(4 + (kKinds.size() * 52));
    bytes[0] = static_cast<std::byte>(kKinds.size());
    const auto put16 = [&bytes](std::size_t at, std::uint16_t value) {
        bytes[at] = static_cast<std::byte>(value & 0xFFU);
        bytes[at + 1] = static_cast<std::byte>(value >> 8U);
    };
    for (std::size_t i = 0; i < kKinds.size(); ++i) {
        const std::size_t at = 4 + (i * 52);
        put16(at + 32, kKinds[i].id);
        put16(at + 34, 16);
        put16(at + 36, 16);
        put16(at + 38, kKinds[i].flags);
        put16(at + 42, kKinds[i].lifetime);
        put16(at + 46, kKinds[i].speed);
    }
    return mm6r::data::ObjectList::parse(bytes).value();
}

// A world on oute3 with one monster of index 4 at `at`, a kind of
// `hostility` going 200 units a second with a Short Move (1024), and the
// actions of rules/mm6.json.
struct WanderingWorld {
    FakeMaps maps;
    mm6r::data::MonsterList list;
    mm6r::data::MonsterTable kinds;
    mm6r::data::MapStats::Map row;
    World world;

    WanderingWorld(std::array<std::int16_t, 3> at, int hostility,
                   const std::function<void(mm6r::rules::MonsterActRules&)>& change = {},
                   std::function<void(mm6r::data::OdmMap&)> shape = {}, std::size_t points = 1,
                   const std::string& missile = "0", const std::string& treasure = "0", int quest = 0,
                   const std::string& flies = "N")
        : world(maps, kTravel) {
        maps.shapeLand = std::move(shape);
        maps.objectKinds = missileKinds();
        maps.outdoorSpawns.assign(
            points, {.position = {at[0], at[1], at[2]}, .radius = 0, .kind = 1, .index = 4, .attributes = 0});
        list = mm6r::data::MonsterList::parse(mm6r::test::monsterList({{.name = "PeasA",
                                                                        .standing = "",
                                                                        .height = 150,
                                                                        .radius = 30,
                                                                        .sounds = {1000, 1001, 1002, 1003}}}))
                   .value();
        const auto table = mm6r::data::TabTable::parse(
            "1\tPeasA\tPeasant\t1\t10\t0\t5\t" + treasure + "\t" + std::to_string(quest) + "\t" + flies +
                "\tShort\tNormal\t" + std::to_string(hostility) + "\t200\t100\t0\t0\tPhys\t1D3\t" + missile +
                "\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\t0\r\n",
            "MONSTERS.TXT");
        REQUIRE(table.ok());
        kinds = mm6r::data::MonsterTable::parse(table.value());
        REQUIRE(kinds.byNumber(1) != nullptr);
        row.monsters[0] = {.percent = 100, .picture = "Peas", .difficulty = 1, .least = 1, .most = 1};
        mm6r::rules::SpawnRules spawn;
        spawn.fixedFrom = 4;
        spawn.letters = "ABC";
        spawn.variants = {{100, 0}};
        spawn.angleUnits = 2048;
        spawn.most = 500;
        world.setMonsterSpawn({.rules = spawn,
                               .mapOf = [this](std::string_view) { return &row; },
                               .kinds = &kinds,
                               .list = &list,
                               .sectorOf = {}});
        std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
        const std::string json((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        auto rules = mm6r::rules::parseMonsterActs(json, "mm6.json");
        REQUIRE(rules.ok());
        if (change) {
            change(rules.value());
        }
        world.setMonsterActs(rules.value(), [](std::uint16_t, mm6r::data::MonsterPose) { return 64; });
        world.seed(7);
        REQUIRE(world.enter("oute3.odm", {}).ok());
        REQUIRE(world.monsters().size() == points);
    }

    // Steps until the monster walks; false if it never does in a minute.
    bool untilWalking() {
        for (int i = 0; i < 60 * 128; ++i) {
            REQUIRE(world.step({}, kMovement, 1.0f / 128.0f).ok());
            const auto state = world.monsterActs()[0].state;
            if (state == mm6r::game::MonsterState::Tethered || state == mm6r::game::MonsterState::Pursuing) {
                return true;
            }
        }
        return false;
    }
};

// The monsters keep to their places: where one wanders is by the rolls.
void standsStill(mm6r::rules::MonsterActRules& rules) {
    rules.wanderRadius = {};
}

Vec3 placeOf(const mm6r::data::DlvMonster& monster) {
    return {static_cast<float>(monster.position[0]), static_cast<float>(monster.position[1]),
            static_cast<float>(monster.position[2])};
}

} // namespace

TEST_CASE("World: an encounter while resting in a dungeon comes into the party's own room, on its floor" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& rules = mm6Ruleset();
    World world(maps.value(), rules.travel);
    const auto sectorOf = [&world](Vec3 point) -> std::optional<std::size_t> {
        const auto* map = world.indoor();
        return map != nullptr ? mm6r::render::findSector(map->geometry, point) : std::nullopt;
    };
    world.setRestRules(rules.rest);
    world.setMonsterSpawn(
        {.rules = rules.spawn,
         .mapOf = [&](std::string_view file) { return catalog.value().mapStats().find(file); },
         .kinds = &catalog.value().monsterKinds(),
         .list = &catalog.value().monsters(),
         .sectorOf = sectorOf});
    REQUIRE(world.enterAtStart("d01.blv").ok());
    const auto* row = catalog.value().mapStats().find("d01.blv");
    REQUIRE(row != nullptr);
    REQUIRE(row->encounterPercent > 0);
    const auto before = world.monsters().size();
    bool came = false;
    for (int i = 0; i < 1000 && !came; ++i) {
        came = world.restEncounter();
    }
    REQUIRE(came);
    const auto monsters = world.monsters();
    REQUIRE(monsters.size() > before);
    const auto& first = monsters[before];
    const Vec3 at(static_cast<float>(first.position[0]), static_cast<float>(first.position[1]),
                  static_cast<float>(first.position[2]));
    const Vec3 party = world.party().position;
    const float away = std::hypot(at.x - party.x, at.y - party.y);
    CHECK(away >= 255.0f);
    CHECK(away <= 768.0f);
    CHECK(sectorOf(at + Vec3(0.0f, 0.0f, 1.0f)) == sectorOf(party + Vec3(0.0f, 0.0f, 1.0f)));
    CHECK(std::abs(at.z - party.z) <= 1024.0f);
}

TEST_CASE(
    "World: an encounter as Rest & Heal begins comes round the party, out of the buildings, as the exe") {
    FakeMaps maps;
    const auto list = mm6r::data::MonsterList::parse(
        mm6r::test::monsterList({{.name = "ImpA", .standing = ""}, {.name = "ImpB", .standing = ""}}));
    REQUIRE(list.ok());
    const auto table = mm6r::data::TabTable::parse("1\tImpA\tLittle Imp\t1\t11\r\n"
                                                   "2\tImpB\tBig Imp\t2\t22\r\n",
                                                   "MONSTERS.TXT");
    REQUIRE(table.ok());
    const auto kinds = mm6r::data::MonsterTable::parse(table.value());
    mm6r::data::MapStats::Map row;
    row.encounterPercent = 100;
    row.monsters[0] = {.percent = 100, .picture = "Imp", .difficulty = 1, .least = 2, .most = 2};
    const auto& rules = mm6Ruleset();
    const auto make = [&](bool monsterOnMap) {
        maps.outdoorSpawns.clear();
        if (monsterOnMap) {
            maps.outdoorSpawns.push_back(
                {.position = {6000, 6000, 0}, .radius = 0, .kind = 1, .index = 1, .attributes = 0});
        }
        auto world = std::make_unique<World>(maps, kTravel);
        world->setRestRules(rules.rest);
        world->setMonsterSpawn(
            {.rules = rules.spawn,
             .mapOf = [&row](std::string_view file) { return file == "oute3.odm" ? &row : nullptr; },
             .kinds = &kinds,
             .list = &list.value(),
             .sectorOf = {}});
        REQUIRE(world->enter("oute3.odm", {}).ok());
        return world;
    };

    // Two come, the first 512 to 1535 away from the party.
    {
        const auto world = make(true);
        REQUIRE(world->monsters().size() == 2);
        CHECK(world->restEncounter());
        const auto monsters = world->monsters();
        REQUIRE(monsters.size() == 4);
        CHECK(monsters[2].name == "Little Imp");
        const float away = std::hypot(static_cast<float>(monsters[2].position[0]),
                                      static_cast<float>(monsters[2].position[1]));
        CHECK(away >= 511.0f);
        CHECK(away <= 1536.0f);
    }
    // None with no monster of the map standing.
    CHECK_FALSE(make(false)->restEncounter());
    // None where the map's percent is 0.
    row.encounterPercent = 0;
    CHECK_FALSE(make(true)->restEncounter());
    row.encounterPercent = 100;
    // None inside a building: one round the party reaches past every place.
    mm6r::data::OdmModel hall;
    hall.center = {0, 0, 0};
    hall.radius = 2000;
    maps.models = {hall};
    {
        const auto world = make(true);
        CHECK_FALSE(world->restEncounter());
        CHECK(world->monsters().size() == 2);
    }
}

TEST_CASE("game: the guard of a castle's door greets, lets in and, at Ironfist, sees off, as the exe" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    world.setSounds(mm6Ruleset().sounds);
    REQUIRE(world.enter("outd3.odm", {.position = {-1000.0f, 2000.0f, 0.0f}, .yaw = 0.0f}).ok());
    const auto heard = [&world](std::uint32_t id) {
        return std::ranges::any_of(world.takeSounds(), [id](const auto& sound) { return sound.id == id; });
    };
    world.runEvent(43);
    REQUIRE(world.atEntrance());
    CHECK(heard(30901));
    world.leaveHouse();
    CHECK(heard(30903));
    world.runEvent(43);
    (void)world.takeSounds();
    REQUIRE(world.goThrough().ok());
    CHECK(heard(30902));
    // Out of the throne room no guard speaks.
    world.leaveHouse();
    CHECK_FALSE(heard(30903));
    // Another word lets it in on the prince's quest, the prince with it (the
    // door's event asks only then).
    world.setQuestBits({90, 95});
    REQUIRE(world.hire({.name = "The prince", .npc = 13}));
    world.runEvent(43);
    REQUIRE(world.atEntrance());
    (void)world.takeSounds();
    REQUIRE(world.goThrough().ok());
    CHECK(heard(30903));
}

TEST_CASE("game: every wand the magic shops sell is charged, as its row of ITEMS.TXT says" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto& shops = mm6Ruleset().shops;
    const auto& items = maps.value().items();
    const auto& bonuses = maps.value().itemBonuses();
    const mm6r::rules::ItemTables tables{.items = &items,
                                         .standard = &bonuses.standard,
                                         .special = &bonuses.special,
                                         .random = &bonuses.random};
    std::minstd_rand engine(7);
    const mm6r::rules::Random random = [&engine](std::size_t count) { return engine() % count; };
    int wands = 0;
    for (const auto& house : maps.value().houses().houses()) {
        const auto* kind = shops.kindOf(house.type);
        const auto* goods = shops.goodsOf(house.number, false);
        if (kind == nullptr || goods == nullptr || kind->type != "Magic Shop") {
            continue;
        }
        for (int stock = 0; stock < 20; ++stock) {
            for (const auto& item : shopStock(shops, *kind, *goods, tables, random)) {
                const auto* row = items.find(item.number);
                if (row != nullptr && row->equipStat == "WeaponW") {
                    ++wands;
                    CAPTURE(item.number);
                    CHECK(item.charges > 0);
                    CHECK(item.charges >= row->mod2);
                    CHECK(item.charges <= row->mod2 + 5);
                }
            }
        }
    }
    CHECK(wands > 0);
}

TEST_CASE("game: a shop's keeper sees off who bought and who did not, and the party answers, as the exe" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    const auto& sounds = mm6Ruleset().sounds;
    world.setSounds(sounds);
    REQUIRE(world.enter("outd3.odm", {}).ok());
    constexpr std::uint16_t kEvent = 2; // the door of its weapon shop
    world.clock().setTicks(std::uint64_t{12 * 60} * mm6r::game::GameClock::kTicksPerMinute); // noon
    const auto* smith = maps.value().houses().find(3);
    REQUIRE(smith != nullptr);
    const auto says = [&](std::string_view said) {
        return mm6r::rules::keeperSays(sounds, smith->picture, said);
    };
    REQUIRE(says("leftRich") != 0);
    const auto heard = [&world](std::uint32_t id) {
        return std::ranges::any_of(world.takeSounds(), [id](const auto& sound) { return sound.id == id; });
    };
    const auto visit = [&world] {
        world.runEvent(kEvent);
        REQUIRE(world.house() != nullptr);
        REQUIRE(world.house()->number == 3);
        (void)world.takeSounds();
    };
    const auto answered = [&world](float seconds) {
        bool found = false;
        for (float t = 0.0f; t < seconds; t += 0.1f) {
            REQUIRE(world.step({}, kMovement, 0.1f).ok());
            for (const auto& [character, name] : world.takeReactions()) {
                found = found || name == "snubbed";
            }
        }
        return found;
    };
    world.roster().gold = 100;
    visit();
    world.leaveHouse();
    CHECK_FALSE(heard(says("leftRich")));
    CHECK_FALSE(answered(5.0f));
    world.roster().gold = 10001;
    visit();
    world.leaveHouse();
    CHECK(heard(says("leftRich")));
    CHECK_FALSE(answered(2.5f));
    CHECK(answered(1.0f));
    // Something sold: thanked, and nothing to answer.
    world.roster().characters[0].items = {{.number = 1}};
    world.roster().characters[0].inventory[0] = 1;
    visit();
    REQUIRE(world.sell(0, 5));
    world.leaveHouse();
    CHECK(heard(says("leftDealt")));
    CHECK_FALSE(answered(5.0f));
}

TEST_CASE("World: a hostile monster goes round a wall to the party, and walks home from one far off") {
    // A wall of both sides between the two, 1600 long.
    const auto wall = [](mm6r::data::OdmMap& map) {
        mm6r::data::OdmModel model;
        model.vertices = {{500, -800, 0}, {500, 800, 0}, {500, 800, 400}, {500, -800, 400}};
        mm6r::data::OdmFace front;
        front.vertices = {3, 2, 1, 0};
        front.normal = {-65536, 0, 0};
        mm6r::data::OdmFace back;
        back.vertices = {0, 1, 2, 3};
        back.normal = {65536, 0, 0};
        model.faces = {front, back};
        map.models = {model};
    };
    const auto nearest = [&wall](bool ways) {
        WanderingWorld w(
            {1200, 0, 0}, 4,
            [ways](auto& rules) {
                if (!ways) {
                    rules.ways.reset();
                }
            },
            wall);
        float least = 1.0e9f;
        for (int i = 0; i < 15 * 128; ++i) {
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
            const Vec3 at = placeOf(w.world.monsters()[0]);
            if (at.x < 500.0f) {
                least = std::min(least, glm::length(at - w.world.party().position));
            }
        }
        return least;
    };
    CHECK(nearest(true) < 400.0f);

    // Away from the party, past where the exe's monsters act, calmly back.
    WanderingWorld w({1200, 0, 0}, 4, {}, wall);
    for (int i = 0; i < 15 * 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    const Vec3 start(1200.0f, 0.0f, 0.0f);
    auto far = w.world.party();
    far.position = {-9000.0f, 0.0f, 0.0f};
    CHECK(glm::length(placeOf(w.world.monsters()[0]) - start) > 1024.0f);
    for (int i = 0; i < 30 * 128; ++i) {
        w.world.placeParty(far);
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        const auto state = w.world.monsterActs()[0].state;
        if (i > 2 * 128) {
            CHECK(state != mm6r::game::MonsterState::Pursuing);
        }
    }
    CHECK(glm::length(placeOf(w.world.monsters()[0]) - start) <= 300.0f);
}

TEST_CASE("World: a hostile monster that sees the party goes round what holds it on the way") {
    // A wall of both sides, 300 long and too low to hide the party.
    const auto wall = [](mm6r::data::OdmMap& map) {
        mm6r::data::OdmModel model;
        model.vertices = {{900, -150, 0}, {900, 150, 0}, {900, 150, 45}, {900, -150, 45}};
        mm6r::data::OdmFace front;
        front.vertices = {3, 2, 1, 0};
        front.normal = {-65536, 0, 0};
        mm6r::data::OdmFace back;
        back.vertices = {0, 1, 2, 3};
        back.normal = {65536, 0, 0};
        model.faces = {front, back};
        map.models = {model};
    };
    const auto least = [&wall](bool ways) {
        WanderingWorld w(
            {1000, 0, 0}, 4,
            [ways](auto& rules) {
                if (!ways) {
                    rules.ways.reset();
                }
            },
            wall);
        float nearest = 1.0e9f;
        for (int i = 0; i < 8 * 128; ++i) {
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
            nearest =
                std::min(nearest, glm::length(placeOf(w.world.monsters()[0]) - w.world.party().position));
        }
        return nearest;
    };
    CHECK(least(false) > 800.0f);
    CHECK(least(true) < 400.0f);
}

TEST_CASE("World: a monster strikes over a low wall the party stands behind, and not over a high one") {
    const auto blows = [](std::int16_t height) {
        // A wall of both sides between the two, long enough to have no way round.
        const auto wall = [height](mm6r::data::OdmMap& map) {
            constexpr std::int16_t kHalf = 20000;
            mm6r::data::OdmModel model;
            model.vertices = {{100, -kHalf, 0}, {100, kHalf, 0}, {100, kHalf, height}, {100, -kHalf, height}};
            mm6r::data::OdmFace front;
            front.vertices = {3, 2, 1, 0};
            front.normal = {-65536, 0, 0};
            mm6r::data::OdmFace back;
            back.vertices = {0, 1, 2, 3};
            back.normal = {65536, 0, 0};
            model.faces = {front, back};
            map.models = {model};
        };
        WanderingWorld w({200, 0, 0}, 4, {}, wall);
        w.world.setMonsterBlows(mm6Ruleset().monsterBlows);
        std::size_t count = 0;
        for (int i = 0; i < 10 * 128; ++i) {
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
            count += w.world.takeMonsterBlows().size();
        }
        return count;
    };
    CHECK(blows(90) > 0);
    CHECK(blows(400) == 0);
}

TEST_CASE("World: in the Abandoned Temple the monsters go round the hanging lamps before them" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& rules = mm6Ruleset();
    // How many of those a lamp stands before come to the party beyond it,
    // each alone in a world of its own (not held up by others woken before).
    const auto play = [&](bool ways) {
        const auto make = [&] {
            auto made = std::make_unique<World>(maps.value(), rules.travel);
            World* const raw = made.get();
            made->setMonsterSpawn(
                {.rules = rules.spawn,
                 .mapOf = [&](std::string_view file) { return catalog.value().mapStats().find(file); },
                 .kinds = &catalog.value().monsterKinds(),
                 .list = &catalog.value().monsters(),
                 .sectorOf = [raw](Vec3 point) -> std::optional<std::size_t> {
                     const auto* map = raw->indoor();
                     return map != nullptr ? mm6r::render::findSector(map->geometry, point) : std::nullopt;
                 }});
            auto acts = rules.monsterActs;
            if (!ways) {
                acts.ways.reset();
            }
            made->setMonsterActs(acts, [](std::uint16_t, mm6r::data::MonsterPose) { return 64; });
            REQUIRE(made->enterAtStart("d02.blv").ok());
            return made;
        };
        const auto first = make();
        World& world = *first;
        std::pair<std::size_t, std::size_t> seen{0, 0}; // those tried, those that came
        std::set<std::size_t> tried;
        std::vector<Vec3> lamps;
        for (const auto& decoration : world.indoor()->geometry.decorations) {
            const auto* kind = maps.value().decorations().find(decoration.name);
            const Vec3 at(static_cast<float>(decoration.position[0]),
                          static_cast<float>(decoration.position[1]),
                          static_cast<float>(decoration.position[2]));
            const auto floor = world.collider().floorUnder(at, at.z);
            if (kind != nullptr && kind->radius >= 30 && floor && at.z > *floor + 20.0f &&
                at.z < *floor + 150.0f) {
                lamps.push_back(at);
            }
        }
        for (const Vec3 lamp : lamps) {
            for (std::size_t i = 0; i < world.monsters().size() && seen.first < 12; ++i) {
                const Vec3 at = placeOf(world.monsters()[i]);
                const glm::vec2 way = glm::vec2(lamp) - glm::vec2(at);
                const float apart = glm::length(way);
                if (tried.contains(i) || apart < 150.0f || apart > 1500.0f) {
                    continue;
                }
                Vec3 beyond(glm::vec2(lamp) + (way / apart * 450.0f), lamp.z + 40.0f);
                const auto floor = world.collider().floorUnder(beyond, beyond.z);
                const Vec3 lift(0.0f, 0.0f, 50.0f);
                if (!floor || std::abs(*floor - at.z) > 200.0f ||
                    !world.collider().clear(at + lift, Vec3(glm::vec2(beyond), *floor) + lift)) {
                    continue;
                }
                beyond.z = *floor;
                tried.insert(i);
                ++seen.first;
                const auto alone = make();
                auto placement = alone->party();
                placement.position = beyond;
                float least = 1.0e9f;
                for (int step = 0; step < 60 * 12; ++step) {
                    alone->placeParty(placement);
                    REQUIRE(alone->step({}, rules.movement, 1.0f / 60.0f).ok());
                    least = std::min(least, glm::length(placeOf(alone->monsters()[i]) - beyond));
                }
                seen.second += least < 320.0f + static_cast<float>(alone->monsters()[i].radius) ? 1 : 0;
            }
        }
        return seen;
    };
    const auto exe = play(false);
    const auto ours = play(true);
    MESSAGE("came ", ours.second, " of ", ours.first, " (without ways ", exe.second, " of ", exe.first, ")");
    CHECK(ours.first > 0);
    CHECK(ours.second * 2 > ours.first);
    CHECK(ours.second > exe.second);
}

TEST_CASE("World: a monster goes round others in its way on either side") {
    WanderingWorld w({1000, 0, 0}, 4);
    // A row of five touching each other, turned to stone, across its way.
    const auto one = [](std::int16_t x, std::int16_t y, bool stone) {
        mm6r::data::DlvMonster monster;
        monster.kind = 1;
        monster.hitPoints = 10;
        monster.hostility = 4;
        monster.radius = 30;
        monster.height = 150;
        monster.position = {x, y, 0};
        monster.startPosition = monster.position;
        if (stone) {
            monster.spells[5] = {.expires = std::int64_t{1} << 40, .power = 1, .mastery = 1};
        }
        return monster;
    };
    w.maps.savedLand.header.at(4) = std::byte{1};
    w.maps.savedLand.monsters = {one(1200, 0, false)};
    for (const auto y : std::to_array<std::int16_t>({-120, -60, 0, 60, 120})) {
        w.maps.savedLand.monsters.push_back(one(700, y, true));
    }
    REQUIRE(w.world.enter("outd3.odm", {}).ok());
    REQUIRE(w.world.monsters().size() == 6);
    for (int i = 0; i < 10 * 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(placeOf(w.world.monsters()[0]).x < 500.0f);
    CHECK(w.world.monsters()[3].position == std::array<std::int16_t, 3>{700, 0, 0});
}

TEST_CASE("World: a monster of a damaged save larger than any kind is as large as its own") {
    WanderingWorld w({1000, 0, 0}, 0);
    w.list = mm6r::data::MonsterList::parse(
                 mm6r::test::monsterList({{.name = "PeasA", .standing = "", .height = 150, .radius = 30},
                                          {.name = "HydraA", .standing = "", .height = 400, .radius = 200}}))
                 .value();
    constexpr std::uint16_t kDamaged = 65535;
    const auto one = [](std::uint8_t kind, std::array<std::int16_t, 3> at, std::uint16_t radius,
                        std::uint16_t height) {
        mm6r::data::DlvMonster monster;
        monster.kind = kind;
        monster.hitPoints = 10;
        monster.radius = radius;
        monster.height = height;
        monster.position = at;
        monster.startPosition = at;
        return monster;
    };
    const std::vector<mm6r::data::DlvMonster> stored = {
        one(1, {2000, 0, 0}, kDamaged, kDamaged),
        one(2, {-2000, 0, 0}, kDamaged, 380),
        one(1, {0, 2000, 0}, 30, kDamaged),
        one(200, {0, -2000, 0}, kDamaged, kDamaged), // of no kind there is
        one(1, {3000, 0, 0}, 46, 140),               // unlike its kind, as some of the original's maps
    };
    using Body = std::pair<std::uint16_t, std::uint16_t>;
    const std::vector<Body> wanted = {{30, 150}, {200, 380}, {30, 150}, {200, 400}, {46, 140}};
    const auto bodies = [](std::span<const mm6r::data::DlvMonster> monsters) {
        std::vector<Body> out;
        for (const auto& monster : monsters) {
            out.emplace_back(monster.radius, monster.height);
        }
        return out;
    };
    w.maps.savedLand.header.at(4) = std::byte{1};
    w.maps.savedLand.monsters = stored;
    w.maps.indoorMap.state.header.at(4) = std::byte{1};
    w.maps.indoorMap.state.monsters = stored;

    REQUIRE(w.world.enter("d01.blv", {}).ok());
    CHECK(bodies(w.world.monsters()) == wanted);
    REQUIRE(w.world.enter("outd3.odm", {}).ok());
    CHECK(bodies(w.world.monsters()) == wanted);
    // The party, 2000 off, is not thrown out of them: it walks.
    for (int i = 0; i < 64; ++i) {
        REQUIRE(w.world.step({.forward = 1.0f}, kMovement, 1.0f / 128.0f).ok());
    }
    const float gone = glm::length(mm6r::Vec2(w.world.party().position));
    CHECK(gone > 100.0f);
    CHECK(gone < 400.0f);
    // Written again: what was sound as it was.
    const auto files = w.world.exportMaps();
    const auto land = std::ranges::find(files, "outd3.ddm", &World::MapFile::name);
    REQUIRE(land != files.end());
    const auto written = mm6r::data::parseDdm(land->bytes, "outd3.ddm");
    REQUIRE(written.ok());
    CHECK(bodies(written.value().monsters) == wanted);
}

TEST_CASE("game: a monster as wide as a map in a save of d01 is as wide as its kind, the maps' own stay" *
          doctest::skip(!mm6r::test::hasData())) {
    auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto spawnIn = [&](World& world) {
        world.setMonsterSpawn(
            {.rules = mm6Ruleset().spawn,
             .mapOf = [&](std::string_view file) { return catalog.value().mapStats().find(file); },
             .kinds = &catalog.value().monsterKinds(),
             .list = &catalog.value().monsters(),
             .sectorOf = {}});
    };
    // Some of these are wider or lower than their kind.
    int unlike = 0;
    for (const std::string name : {"d04", "d08", "pyramid", "zdwj02"}) {
        CAPTURE(name);
        const auto stored = maps.value().indoorAnew(name);
        REQUIRE(stored.ok());
        World world(maps.value(), kTravel);
        spawnIn(world);
        REQUIRE(world.enter(name + ".blv", {}).ok());
        const auto& own = stored.value().state.monsters;
        REQUIRE(world.monsters().size() >= own.size());
        for (std::size_t i = 0; i < own.size(); ++i) {
            CHECK(world.monsters()[i].radius == own[i].radius);
            CHECK(world.monsters()[i].height == own[i].height);
            const auto* kind = catalog.value().monsters().byId(own[i].kind);
            REQUIRE(kind != nullptr);
            unlike += kind->radius != own[i].radius || kind->height != own[i].height ? 1 : 0;
        }
    }
    CHECK(unlike > 0);

    World before(maps.value(), kTravel);
    spawnIn(before);
    REQUIRE(before.enterAtStart("d01.blv").ok());
    auto state = before.exportMaps().at(0).bytes;
    constexpr std::size_t kFirst = 883 + 4; // of the monsters in a *.dlv
    constexpr std::size_t kMonster = 548;
    constexpr std::size_t kBody = 0x78;
    REQUIRE(before.monsters().size() > 1);
    std::ranges::fill(std::span(state).subspan(kFirst + kMonster + kBody, 4), std::byte{0xFF});
    const auto packed = mm6r::test::deflate(state);
    auto entry = mm6r::test::LodBuilder::mapEntry(static_cast<std::uint32_t>(packed.size()),
                                                  static_cast<std::uint32_t>(state.size()));
    std::ranges::copy(packed, entry.begin() + 8);
    auto save = mm6r::data::LodArchive::fromBytes(
        mm6r::test::LodBuilder("MMVI", "a save").directory("maps").entry("d01.dlv", entry).build(),
        "save.mm6");
    REQUIRE(save.ok());
    maps.value().setSaved(std::make_shared<const mm6r::data::LodArchive>(std::move(save).value()));
    World world(maps.value(), kTravel);
    spawnIn(world);
    REQUIRE(world.enterAtStart("d01.blv").ok());
    REQUIRE(world.monsters().size() == before.monsters().size());
    for (std::size_t i = 0; i < world.monsters().size(); ++i) {
        CAPTURE(i);
        CHECK(world.monsters()[i].radius == before.monsters()[i].radius);
        CHECK(world.monsters()[i].height == before.monsters()[i].height);
    }
}

TEST_CASE("World lets a monster near the party wander about its place") {
    WanderingWorld w({1000, 0, 0}, 0);
    const Vec3 start = placeOf(w.world.monsters()[0]);
    float farthest = 0.0f;
    bool moved = false;
    for (int i = 0; i < 30 * 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        const Vec3 at = placeOf(w.world.monsters()[0]);
        moved = moved || at != start;
        farthest = std::max(farthest, glm::length(mm6r::Vec2(at - start)));
        const auto state = w.world.monsterActs()[0].state;
        CHECK((state == mm6r::game::MonsterState::Tethered || state == mm6r::game::MonsterState::Standing));
    }
    CHECK(moved);
    CHECK(farthest < 3.0f * 1024.0f);
}

TEST_CASE("World::mapMarks marks the monsters the party has been near, as Wizard Eye") {
    WanderingWorld near({1000, 0, 0}, 0);
    CHECK(near.world.mapMarks(false).empty()); // not yet near
    REQUIRE(near.world.step({}, kMovement, 1.0f / 128.0f).ok());
    const auto marks = near.world.mapMarks(true);
    REQUIRE(marks.size() == 1);
    CHECK(marks[0].kind == World::MapMark::Kind::Monster); // peaceful: green
    CHECK(marks[0].at.x == doctest::Approx(placeOf(near.world.monsters()[0]).x));
    WanderingWorld far({10000, 0, 0}, 0);
    REQUIRE(far.world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK(far.world.mapMarks(true).empty());
}

TEST_CASE("World: a monster paralyzed stands still, charmed is peaceful till the spell ends") {
    WanderingWorld w({1000, 0, 0}, 4);
    REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    const std::array<std::size_t, 1> one{0};
    const mm6r::rules::CombatRules combat;
    // Paralyzed for 10 seconds of game time (no resistance roll).
    const auto paralyze = w.world.monsterActRules().spellSlots.at("paralyze");
    const auto ticks = static_cast<std::int64_t>(10 * mm6r::game::GameClock::kTicksPerMinute / 60);
    REQUIRE(w.world.layOn(one, {.slot = paralyze, .ticks = ticks}, std::nullopt, combat).size() == 1);
    CHECK(w.world.spellOn(0, "paralyze"));
    const Vec3 held = placeOf(w.world.monsters()[0]);
    for (int i = 0; i < 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(placeOf(w.world.monsters()[0]) == held);
    w.world.clock().setTicks(w.world.clock().ticks() + static_cast<std::uint64_t>(2 * ticks));
    REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK_FALSE(w.world.spellOn(0, "paralyze"));
    // Charmed: peaceful while it lasts, its kind's hostility again after.
    const auto charm = w.world.monsterActRules().spellSlots.at("charm");
    REQUIRE(w.world.layOn(one, {.slot = charm, .ticks = ticks}, std::nullopt, combat).size() == 1);
    REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK(w.world.monsters()[0].hostility == 0);
    w.world.clock().setTicks(w.world.clock().ticks() + static_cast<std::uint64_t>(2 * ticks));
    REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK_FALSE(w.world.spellOn(0, "charm"));
    CHECK(w.world.monsters()[0].hostility == 4);
}

TEST_CASE("World leaves a monster far from the party standing and fidgeting where it is") {
    WanderingWorld w({10000, 0, 0}, 0);
    const Vec3 start = placeOf(w.world.monsters()[0]);
    for (int i = 0; i < 10 * 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        const auto state = w.world.monsterActs()[0].state;
        CHECK((state == mm6r::game::MonsterState::Standing || state == mm6r::game::MonsterState::Fidgeting));
    }
    CHECK(placeOf(w.world.monsters()[0]) == start);
    CHECK(w.world.monsters()[0].yaw == 1024); // turned to the party, to the west
}

TEST_CASE("World stops a peaceful monster that walks into the party to face it; a hostile one strikes") {
    for (const int hostility : {0, 4}) {
        WanderingWorld w({1000, 0, 0}, hostility);
        REQUIRE(w.untilWalking());
        const auto& monster = w.world.monsters()[0];
        const float yaw = static_cast<float>(monster.yaw) * std::numbers::pi_v<float> / 1024.0f;
        const Vec3 ahead = placeOf(monster) + (Vec3(std::cos(yaw), std::sin(yaw), 0.0f) * 41.0f);
        w.world.placeParty({.position = ahead});
        const Vec3 before = placeOf(monster);
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        CHECK(placeOf(w.world.monsters()[0]) == before);
        if (hostility == 0) {
            CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Interacting);
            CHECK(w.world.monsterActs()[0].length == 256);
        } else {
            CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::MeleeAttack);
            CHECK(w.world.monsterActs()[0].recovery > 0);
        }
    }
}

TEST_CASE("World keeps a land monster out of the water and a water monster in it, as the exe") {
    // Land west of x 1536, water east of it.
    const auto shore = [](mm6r::data::OdmMap& map) {
        for (std::size_t cell = 0; cell < map.tiles.size(); ++cell) {
            if (cell % mm6r::data::kOdmCells >= 67) {
                map.tiles[cell] = 1;
            }
        }
    };
    for (const bool waterKind : {false, true}) {
        CAPTURE(waterKind);
        const auto kinds = [waterKind](mm6r::rules::MonsterActRules& rules) {
            rules.waterKinds = waterKind ? std::vector<int>{1} : std::vector<int>{};
        };
        const std::int16_t x = waterKind ? 1650 : 1500;
        WanderingWorld w({x, 0, 0}, 0, kinds, shore);
        const auto& tiles = w.maps.tileTable;
        const auto& map = *w.world.outdoor();
        REQUIRE(mm6r::game::overWater(map.geometry, tiles, placeOf(w.world.monsters()[0])) == waterKind);
        bool fled = false;
        for (int i = 0; i < 60 * 128; ++i) {
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
            CHECK(mm6r::game::overWater(map.geometry, tiles, placeOf(w.world.monsters()[0])) == waterKind);
            fled = fled || w.world.monsterActs()[0].state == mm6r::game::MonsterState::Fleeing;
        }
        CHECK(fled);
    }
}

TEST_CASE("World: a monster does not walk up a steep slope, it slides as the party, found in the exe") {
    // Level ground east of x 3072; west of it a slope rising 1280 a cell of
    // 512 (about 68 degrees, steeper than the steepest climb), up to the
    // party.
    const auto ridge = [](mm6r::data::OdmMap& map) {
        for (std::size_t cell = 0; cell < map.heights.size(); ++cell) {
            const auto column = static_cast<int>(cell % mm6r::data::kOdmCells);
            map.heights[cell] =
                static_cast<std::uint8_t>(column >= 70 ? 0 : std::min(255, (70 - column) * 40));
        }
    };
    WanderingWorld w({3500, 0, 0}, 4, {}, ridge);
    float westmost = 3500.0f;
    for (int i = 0; i < 30 * 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        westmost = std::min(westmost, placeOf(w.world.monsters()[0]).x);
    }
    // It went at the party, up to the foot of the slope and no farther up
    // than a little.
    CHECK(westmost < 3300.0f);
    CHECK(westmost > 3072.0f - 200.0f);
}

TEST_CASE("World moves monsters by steps finer than the map's whole units") {
    WanderingWorld w({1000, 0, 0}, 0);
    REQUIRE(w.untilWalking());
    const Vec3 before = placeOf(w.world.monsters()[0]);
    // A thousand steps a second: 0.2 units each at 200 a second.
    for (int i = 0; i < 100; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 1000.0f).ok());
    }
    CHECK(glm::length(placeOf(w.world.monsters()[0]) - before) > 10.0f);
}

TEST_CASE("World brings a hostile monster near the party at it, as the exe") {
    WanderingWorld w({3000, 0, 0}, 4);
    float nearest = 3000.0f;
    bool struck = false;
    for (int i = 0; i < 30 * 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        nearest = std::min(nearest, glm::length(placeOf(w.world.monsters()[0])));
        struck = struck || w.world.monsterActs()[0].state == mm6r::game::MonsterState::MeleeAttack;
    }
    CHECK(nearest < 307.2f + 30.0f); // within its reach, less its radius
    CHECK(struck);
    // A peaceful one stays about its place.
    WanderingWorld calm({3000, 0, 0}, 0);
    for (int i = 0; i < 30 * 128; ++i) {
        REQUIRE(calm.world.step({}, kMovement, 1.0f / 128.0f).ok());
        CHECK(calm.world.monsterActs()[0].state != mm6r::game::MonsterState::MeleeAttack);
    }
    CHECK(glm::length(placeOf(calm.world.monsters()[0])) > 3000.0f - (3.0f * 1024.0f));
}

TEST_CASE(
    "World lets a hostile monster that shoots fly its missiles at the party, bursting where they strike") {
    WanderingWorld w({3000, 0, 0}, 4, {}, {}, 1, "Fire");
    w.world.setSounds(mm6Ruleset().sounds);
    bool flew = false;
    bool burst = false;
    bool exploded = false;
    for (int i = 0; i < 10 * 128 && !burst; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        for (const auto& sound : w.world.takeSounds()) {
            exploded = exploded || (sound.id == 8 && sound.at.has_value());
        }
        for (const auto& missile : w.world.missiles()) {
            flew = flew || (missile.kind == 520 && !missile.burst);
            burst = burst || (missile.kind == 521 && missile.burst);
        }
    }
    CHECK(flew);
    CHECK(burst);
    CHECK(exploded); // where it struck (read from the exe)
    CHECK(w.world.missilesTaken() > 0);
    // It shoots from afar: it has not come up to the party.
    CHECK(glm::length(placeOf(w.world.monsters()[0])) > 1000.0f);
    // The burst stands out its time, then is gone.
    for (int i = 0; i < 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(std::ranges::none_of(w.world.missiles(),
                               [](const auto& m) { return m.kind == 521 && m.ticks > 96; }));
}

TEST_CASE("World lets a hostile monster at hand strike the party as its attack ends, as the exe") {
    WanderingWorld w({300, 0, 0}, 4);
    w.world.setMonsterBlows(mm6Ruleset().monsterBlows);
    std::vector<World::MonsterBlow> blows;
    bool attacking = false;
    for (int i = 0; i < 10 * 128 && blows.empty(); ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        attacking = attacking || w.world.monsterActs()[0].state == mm6r::game::MonsterState::MeleeAttack;
        blows = w.world.takeMonsterBlows();
    }
    CHECK(attacking);
    REQUIRE(blows.size() == 1);
    CHECK(blows[0].monster == 0);
    CHECK(blows[0].attack == mm6r::rules::MonsterAttack::First);
    CHECK_FALSE(blows[0].object.has_value());
    CHECK_FALSE(blows[0].everyone);
}

TEST_CASE("World lets a monster's missile that strikes the party be its blow, of its object, as the exe") {
    WanderingWorld w({3000, 0, 0}, 4, {}, {}, 1, "Fire");
    w.world.setMonsterBlows(mm6Ruleset().monsterBlows);
    std::vector<World::MonsterBlow> blows;
    for (int i = 0; i < 10 * 128 && blows.empty(); ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        blows = w.world.takeMonsterBlows();
    }
    REQUIRE(blows.size() == 1);
    CHECK(blows[0].object == std::optional<std::uint16_t>(520));
    CHECK(blows[0].attack == mm6r::rules::MonsterAttack::First);
    CHECK_FALSE(blows[0].everyone);
}

TEST_CASE("World tells of a monster's spell that flies nothing, with its sound, and rains one on the party") {
    WanderingWorld w({3000, 0, 0}, 4, [](mm6r::rules::MonsterActRules& rules) {
        rules.missiles.spellWords = {{"FOG", 7}, {"SPARKLE", 8}};
        rules.missiles.spellObjects = {{8, 520}};
    });
    // Its kind from now on casts `spell` whenever it can.
    const auto casting = [&w](const std::string& spell) {
        const auto table = mm6r::data::TabTable::parse(
            "1\tPeasA\tPeasant\t1\t10\t0\t5\t0\t0\tN\tShort\tNormal\t4\t200\t100\t0\t0\tPhys\t1D3\t0\t0\t0"
            "\t0\t0\t100\t" +
                spell + "\t0\t0\t0\t0\t0\t0\r\n",
            "MONSTERS.TXT");
        REQUIRE(table.ok());
        w.kinds = mm6r::data::MonsterTable::parse(table.value());
    };
    w.world.setMonsterBlows(mm6Ruleset().monsterBlows);
    w.world.setSpellSound([](int spell) { return static_cast<std::uint32_t>(7000 + (spell * 10)); });
    const auto stepped = [&w](std::uint32_t id) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        return std::ranges::any_of(w.world.takeSounds(), [id](const auto& sound) { return sound.id == id; });
    };
    casting("Fog,M,3");
    std::vector<World::MonsterCast> casts;
    bool heard = false;
    for (int i = 0; i < 10 * 128 && casts.empty(); ++i) {
        heard = stepped(7070) || heard;
        casts = w.world.takeMonsterCasts();
    }
    REQUIRE(casts.size() == 1);
    CHECK(casts[0].monster == 0);
    CHECK(casts[0].spell == 7);
    CHECK(heard);
    CHECK(w.world.missiles().empty());
    // Rained by it on the party: each the monster's, of its spell.
    REQUIRE(w.world.rainOnParty(0, 520, {.count = 3, .rise = 900.0f, .riseRoll = 100, .spread = 50}));
    CHECK_FALSE(w.world.rainOnParty(0, 1234, {.count = 3, .rise = 900.0f, .riseRoll = 100, .spread = 50}));
    REQUIRE(w.world.missiles().size() == 3);
    const Vec3 party = w.world.party().position;
    CHECK(w.world.missiles()[0].position.x == doctest::Approx(party.x));
    CHECK(w.world.missiles()[0].position.z >= party.z + 900.0f);
    CHECK(w.world.missiles()[0].velocity.z < 0.0f);
    std::vector<World::MonsterBlow> blows;
    bool struck = false;
    for (int i = 0; i < 10 * 128 && blows.empty(); ++i) {
        struck = stepped(7071) || struck;
        blows = w.world.takeMonsterBlows();
    }
    REQUIRE(!blows.empty());
    CHECK(blows[0].monster == 0);
    CHECK(blows[0].attack == mm6r::rules::MonsterAttack::Spell);
    CHECK(struck); // the sound after the cast's, where it strikes
    // One that flies is told of by its missile alone.
    casting("Sparkle,N,3");
    (void)w.world.takeMonsterCasts();
    bool flew = false;
    for (int i = 0; i < 10 * 128 && !flew; ++i) {
        (void)stepped(0);
        flew = std::ranges::any_of(w.world.missiles(), [](const auto& one) {
            return one.attack == mm6r::rules::MonsterAttack::Spell && !one.burst && one.hitSound == 7081;
        });
    }
    CHECK(flew);
    CHECK(w.world.takeMonsterCasts().empty());
}

TEST_CASE("World runs a script's SummonMonsters, CastSpell, SummonObject and SetSnow, as the exe") {
    using mm6r::data::EvtOp;
    std::vector<std::byte> bytes;
    // 3 of the map's first monster, variant A, at 1000, 0, 0.
    addRecord(bytes, 10, 0, EvtOp::SummonMonsters, {1, 1, 3, 0xE8, 3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    // Fireball at Expert of level 5, from 1000, 0, 100 at the party.
    addRecord(bytes, 11, 0, EvtOp::CastSpell,
              {6, 1, 5, 0xE8, 3, 0, 0, 0, 0, 0, 0, 100, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    // 4 of object 520 at a speed of 500, each its own way; then 2 straight up; then no such object.
    addRecord(bytes, 12, 0, EvtOp::SummonObject,
              {8, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0xF4, 1, 0, 0, 4, 1});
    addRecord(bytes, 13, 0, EvtOp::SummonObject,
              {8, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0xF4, 1, 0, 0, 2, 0});
    addRecord(bytes, 14, 0, EvtOp::SummonObject,
              {36, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 4, 0, 0, 0xF4, 1, 0, 0, 2, 0});
    addRecord(bytes, 15, 0, EvtOp::SetSnow, {0, 1});
    addRecord(bytes, 16, 0, EvtOp::SetSnow, {1, 0}); // a kind the exe does not read
    addRecord(bytes, 17, 0, EvtOp::SetSnow, {0, 0});
    WanderingWorld w({3000, 0, 0}, 0);
    w.maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {}});
    REQUIRE(w.world.enter("oute3.odm", {}).ok());
    w.world.setMonsterBlows(mm6Ruleset().monsterBlows);
    const auto before = w.world.monsters().size();

    w.world.runEvent(10);
    REQUIRE(w.world.monsters().size() == before + 3);
    CHECK(placeOf(w.world.monsters()[before]).x == doctest::Approx(1000.0f));
    CHECK(w.world.monsters()[before].yaw == 1024); // facing the party
    REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());

    w.world.runEvent(11);
    const auto casts = w.world.takeScriptCasts();
    REQUIRE(casts.size() == 1);
    CHECK(casts[0].spell.spell == 6);
    CHECK(casts[0].spell.level == 5);
    CHECK(casts[0].spell.mastery == 2);
    CHECK(casts[0].from == Vec3(1000.0f, 0.0f, 100.0f));
    CHECK_FALSE(casts[0].to);
    CHECK_FALSE(w.world.castFrom(casts[0], 1234, 1, 0.0f, 160.0f));
    // From aside, clear of the monsters it summoned there (a trap's bursts on them).
    auto aside = casts[0];
    aside.from = Vec3(1000.0f, 2000.0f, 100.0f);
    REQUIRE(w.world.castFrom(aside, 520, 1, 0.0f, 160.0f));
    std::vector<World::ScriptBlow> blows;
    for (int i = 0; i < 128 && blows.empty(); ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        blows = w.world.takeScriptBlows();
    }
    REQUIRE(blows.size() == 1);
    CHECK(blows[0].spell.spell == 6);
    CHECK(blows[0].spell.level == 5);
    CHECK(w.world.takeMonsterBlows().empty());
    // A fan of three, and a shower over the place.
    const auto flying = [&w] {
        return std::ranges::count_if(w.world.missiles(), [](const auto& one) { return !one.burst; });
    };
    REQUIRE(w.world.castFrom(casts[0], 520, 3, 1.0f, 160.0f));
    CHECK(flying() == 3);
    REQUIRE(w.world.rainFrom(casts[0], 520, {.count = 4, .rise = 900.0f, .riseRoll = 100, .spread = 50}));
    CHECK(flying() == 7);

    REQUIRE(w.world.enter("oute3.odm", {}).ok());
    w.world.runEvent(12);
    REQUIRE(w.world.missiles().size() == 4);
    for (const auto& one : w.world.missiles()) {
        CHECK(glm::length(one.velocity) == doctest::Approx(500.0f));
        CHECK(one.velocity.z >= 500.0f * 0.7f);
        CHECK_FALSE(one.script);
    }
    w.world.runEvent(13);
    REQUIRE(w.world.missiles().size() == 6);
    CHECK(w.world.missiles()[5].velocity.z == doctest::Approx(500.0f));
    w.world.runEvent(14);
    CHECK(w.world.missiles().size() == 6);

    CHECK_FALSE(w.world.snows());
    w.world.runEvent(15);
    CHECK(w.world.snows());
    w.world.runEvent(16);
    CHECK(w.world.snows());
    w.world.runEvent(17);
    CHECK_FALSE(w.world.snows());
    w.world.runEvent(15);
    REQUIRE(w.world.enter("oute3.odm", {}).ok());
    CHECK_FALSE(w.world.snows()); // till the map is left
}

TEST_CASE("World lets no monster's blow reach the party without the rules of blows") {
    WanderingWorld w({300, 0, 0}, 4);
    for (int i = 0; i < 10 * 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        REQUIRE(w.world.takeMonsterBlows().empty());
    }
}

TEST_CASE("World lets an arrow that strikes the party go, with nothing left") {
    WanderingWorld w({3000, 0, 0}, 4, {}, {}, 1, "Arrow");
    w.world.setSounds(mm6Ruleset().sounds);
    bool hit = false;
    for (int i = 0; i < 10 * 128 && w.world.missilesTaken() == 0; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        for (const auto& sound : w.world.takeSounds()) {
            hit = hit || (sound.id == 28 && !sound.at.has_value());
        }
    }
    CHECK(w.world.missilesTaken() > 0);
    CHECK(hit); // the arrow's hit (read from the exe)
    CHECK(std::ranges::none_of(w.world.missiles(), [](const auto& m) { return m.burst; }));
}

namespace {

// Strikes the monster of `w` until a blow hits (a big attack misses seldom).
World::Blow strikeUntilHit(WanderingWorld& w, int damage) {
    const auto& rules = mm6Ruleset();
    World::Blow blow;
    for (int i = 0; i < 20 && !blow.hit; ++i) {
        blow = w.world.strikeMonster(
            0, 1000, [damage](const mm6r::rules::Random&) { return damage; }, rules.combat, rules.characters);
    }
    return blow;
}

} // namespace

TEST_CASE("World lets a hostile monster run for its wounds by its mind until it is struck, as the exe") {
    // 10 hit points, of the mind Normal: it runs below a fifth of them, one
    // at peace as the blow angers it.
    struct Case {
        int hostility;
        int harm;
        bool flees;
    };
    const auto fleeing = [](const WanderingWorld& w) {
        return w.world.monsterActs()[0].state == mm6r::game::MonsterState::Fleeing;
    };
    for (const auto& one : {Case{4, 7, false}, Case{4, 8, false}, Case{4, 9, true}, Case{0, 9, true}}) {
        CAPTURE(one.harm);
        WanderingWorld w({200, 0, 0}, one.hostility);
        REQUIRE(strikeUntilHit(w, one.harm).damage == one.harm);
        const auto runs = [&] {
            for (int i = 0; i < 6 * 128; ++i) {
                REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
                if (fleeing(w)) {
                    return true;
                }
            }
            return false;
        };
        REQUIRE(runs() == one.flees);
        if (!one.flees) {
            continue;
        }
        CHECK_FALSE(w.world.monsters()[0].cornered);
        // Struck as it runs, it turns to fight and runs no more.
        (void)strikeUntilHit(w, 0);
        CHECK(w.world.monsters()[0].cornered);
        while (fleeing(w)) { // the run under way ends
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        }
        CHECK_FALSE(runs());
    }
    // Left alone, it gets away.
    WanderingWorld w({200, 0, 0}, 4);
    REQUIRE(strikeUntilHit(w, 9).damage == 9);
    for (int i = 0; i < 20 * 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(glm::length(placeOf(w.world.monsters()[0])) > 1000.0f);
}

TEST_CASE("World: a weapon's powers harm less the resistance to them, and drain, of the killed too") {
    const auto& rules = mm6Ruleset();
    const auto strike = [&rules](WanderingWorld& w, int damage,
                                 std::vector<mm6r::rules::WeaponPower> powers) {
        World::Blow blow;
        for (int i = 0; i < 20 && !blow.hit; ++i) {
            blow = w.world.strikeMonster(
                0, 1000, [damage](const mm6r::rules::Random&) { return damage; }, rules.combat,
                rules.characters, powers);
        }
        return blow;
    };
    const mm6r::rules::WeaponPower drains{.drains = true};
    const mm6r::rules::WeaponPower cold{.element = "cold", .least = 2, .most = 2, .resistance = 99};
    const mm6r::rules::WeaponPower fire{.element = "fire", .least = 100, .most = 100, .resistance = 99};
    WanderingWorld w({300, 0, 0}, 0);
    const auto blow = strike(w, 5, {drains, cold});
    CHECK(blow.damage == 7);
    CHECK(blow.powerDamage == 2);
    CHECK(blow.drained == 1);
    CHECK(blow.elements == std::vector<std::string>{"cold"});
    CHECK(w.world.monsters()[0].hitPoints == 3);
    // A weapon that does no harm: its power's does, and the monster minds it.
    const auto power = strike(w, 0, {cold});
    CHECK(power.damage == 2);
    CHECK(w.world.monsters()[0].hitPoints == 1);
    CHECK(w.world.monsters()[0].hostility == 4);
    // Killed by the weapon, it is drained as well (the user's decision).
    const auto last = strike(w, 10, {drains});
    CHECK(last.killed);
    CHECK(last.drained == 2);
    // A power kills as well.
    WanderingWorld other({300, 0, 0}, 0);
    const auto burnt = strike(other, 5, {fire, drains});
    CHECK(burnt.killed);
    CHECK(burnt.drained == 1);
    CHECK(burnt.damage == 105);
}

TEST_CASE("World: a weapon that stuns makes the monster it harms recover longer") {
    const auto& rules = mm6Ruleset();
    const auto recovery = [&rules](int damage, int percent) {
        WanderingWorld w({300, 0, 0}, 0);
        World::Blow blow;
        for (int i = 0; i < 20 && !blow.hit; ++i) {
            blow = w.world.strikeMonster(0, 1000, [damage](const mm6r::rules::Random&) { return damage; },
                                         rules.combat, rules.characters, {},
                                         {.percent = percent, .recovery = 1000, .push = 500.0f});
        }
        REQUIRE(blow.hit);
        return w.world.monsterActs()[0].recovery;
    };
    const int usual = recovery(5, 0);
    CHECK(recovery(5, 100) > usual + 1000);
    CHECK(recovery(0, 100) == usual);
}

TEST_CASE("World: what hurts a monster pushes it by its share, a weapon of force the most") {
    const auto& rules = mm6Ruleset();
    const auto pushed = [](int damage, bool force) {
        WanderingWorld w({300, 0, 0}, 0);
        auto combat = mm6Ruleset().combat;
        combat.resistBase = 100000; // it always takes hold
        const float was = placeOf(w.world.monsters()[0]).x;
        World::Blow blow;
        for (int i = 0; i < 20 && !blow.hit; ++i) {
            blow = w.world.strikeMonster(0, 1000, [damage](const mm6r::rules::Random&) { return damage; },
                                         combat, mm6Ruleset().characters, {{.force = force}});
        }
        REQUIRE(blow.damage == damage);
        for (int i = 0; i < 64; ++i) {
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        }
        return placeOf(w.world.monsters()[0]).x - was;
    };
    CHECK(rules.combat.push.speed == doctest::Approx(50.0f));
    // 10 hit points: 1 is two parts of twenty, 4 eight.
    const float little = pushed(1, false);
    const float more = pushed(4, false);
    CHECK(little > 1.0f);
    CHECK(more > 2.0f * little);
    CHECK(pushed(1, true) > more);
    // Unhurt, it is not pushed: it goes its way alike.
    CHECK(pushed(0, true) == doctest::Approx(pushed(0, false)));
}

TEST_CASE("World: a weapon's element is resisted, and does nothing to the immune and to stone") {
    const auto& rules = mm6Ruleset();
    const mm6r::rules::WeaponPower cold{.element = "cold", .least = 8, .most = 8, .resistance = 2};
    const auto struck = [&](const std::string& resistance, bool stone) {
        WanderingWorld w({300, 0, 0}, 0);
        const auto table = mm6r::data::TabTable::parse(
            "1\tPeasA\tPeasant\t1\t10\t0\t5\t0\t0\tN\tShort\tNormal\t0\t200\t100\t0\t0\tPhys\t1D3"
            "\t0\t0\t0\t0\t0\t0\t0\t" +
                resistance + "\t" + resistance + "\t" + resistance + "\t" + resistance + "\t0\t0\r\n",
            "MONSTERS.TXT");
        w.kinds = mm6r::data::MonsterTable::parse(table.value());
        REQUIRE(w.kinds.byNumber(1)->resistances.at(2) == std::optional(std::stoi(resistance)));
        if (stone) {
            const std::array<std::size_t, 1> first{0};
            w.world.layOn(first, {.slot = 5, .ticks = 100000, .power = 1}, std::nullopt, rules.combat);
            REQUIRE(w.world.spellOn(0, "stone"));
        }
        int least = 8;
        for (int i = 0; i < 40; ++i) {
            const auto blow = w.world.strikeMonster(0, 1000, [](const mm6r::rules::Random&) { return 0; },
                                                    rules.combat, rules.characters, {cold});
            if (blow.hit) {
                CHECK(blow.elements.empty() == (blow.damage == 0));
                least = std::min(least, blow.damage);
            }
            if (blow.killed) {
                break;
            }
        }
        return least;
    };
    CHECK(struck("200", false) == 0);
    CHECK(struck("0", true) == 0);
    CHECK(struck("150", false) < 8);
}

TEST_CASE("World: a monster pushed over a drop falls by its weight, not at once on the ground under it") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({505, 0, 8160}, 0, {}, [](mm6r::data::OdmMap& map) {
        for (std::size_t i = 0; i < map.heights.size(); ++i) {
            map.heights[i] = i % 128 <= 65 ? 255 : 0;
        }
    });
    w.world.placeParty({.position = {150.0f, 0.0f, 8160.0f}});
    const float top = placeOf(w.world.monsters()[0]).z;
    auto combat = rules.combat;
    combat.resistBase = 100000;
    World::Blow blow;
    for (int i = 0; i < 20 && !blow.hit; ++i) {
        blow = w.world.strikeMonster(0, 1000, [](const mm6r::rules::Random&) { return 1; }, combat,
                                     rules.characters, {{.force = true}});
    }
    REQUIRE(blow.damage == 1);
    float most = 0.0f;
    for (int i = 0; i < 64; ++i) {
        const float was = placeOf(w.world.monsters()[0]).z;
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        most = std::max(most, was - placeOf(w.world.monsters()[0]).z);
    }
    CHECK(placeOf(w.world.monsters()[0]).z < top - 200.0f);
    CHECK(most < 30.0f);
}

TEST_CASE("World: Stun's missile pushes the monster the way it flew, standing or going at the party") {
    const auto& rules = mm6Ruleset();
    const auto stunned = [&rules](std::uint8_t hostility, float push) {
        WanderingWorld w({1500, 0, 0}, hostility);
        w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
        World::Strike strike{.attack = 0, .missesWithCondition = false, .rollsHit = false};
        strike.stunRecovery = 100000;
        strike.push = push;
        std::optional<float> struckAt;
        for (int tries = 0; tries < 20 && !struckAt; ++tries) {
            REQUIRE(w.world.castMissile(520, 0, Vec3(1.0f, 0.0f, 0.0f), 0.5f, strike, rules.combat,
                                        rules.characters, kMovement));
            for (int i = 0; i < 128 && !struckAt; ++i) {
                const float was = placeOf(w.world.monsters()[0]).x;
                REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
                if (!w.world.takeShotBlows().empty()) {
                    struckAt = was;
                }
            }
        }
        REQUIRE(struckAt);
        float farthest = *struckAt;
        for (int i = 0; i < 128; ++i) {
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
            farthest = std::max(farthest, placeOf(w.world.monsters()[0]).x);
        }
        return farthest - *struckAt;
    };
    for (const std::uint8_t hostility : {std::uint8_t{0}, std::uint8_t{4}}) {
        const float pushed = stunned(hostility, 500.0f);
        CHECK(pushed > 50.0f); // a little
        CHECK(pushed < 150.0f);
    }
    CHECK(stunned(4, 0.0f) < 50.0f);
}

TEST_CASE("World: a monster that flies, killed in the air, falls onto the ground (as the exe's)") {
    WanderingWorld w({200, 0, 300}, 0, {}, {}, 1, "0", "0", 0, "Y");
    const float aloft = placeOf(w.world.monsters()[0]).z;
    REQUIRE(aloft > 200.0f);
    REQUIRE(strikeUntilHit(w, 1000).killed);
    for (int i = 0; i < 3 * 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(placeOf(w.world.monsters()[0]).z < 10.0f);
}

TEST_CASE("World: a monster that flies at the party goes at its top, up or down") {
    WanderingWorld w({1500, 0, 900}, 4, {}, {}, 1, "0", "0", 0, "Y");
    float lowest = placeOf(w.world.monsters()[0]).z;
    for (int i = 0; i < 20 * 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        lowest = std::min(lowest, placeOf(w.world.monsters()[0]).z);
    }
    CHECK(lowest < 400.0f);
    CHECK(lowest > 100.0f); // the party's top, 192 over its feet, not its feet
}

TEST_CASE("World lets the party strike a monster within reach, which turns hostile and flinches") {
    const auto& rules = mm6Ruleset();
    WanderingWorld far({1000, 0, 0}, 0);
    CHECK_FALSE(far.world.withinBlow(0, rules.combat));
    const auto missed = far.world.strikeMonster(
        0, 1000, [](const mm6r::rules::Random&) { return 4; }, rules.combat, rules.characters);
    CHECK_FALSE(missed.reached);
    CHECK_FALSE(missed.rolled);
    CHECK(far.world.monsters()[0].hitPoints == 10);

    WanderingWorld w({300, 0, 0}, 0);
    CHECK(w.world.withinBlow(0, rules.combat));
    CHECK_FALSE(w.world.withinBlow(1, rules.combat)); // none such
    const auto blow = strikeUntilHit(w, 4);
    CHECK(blow.reached);
    REQUIRE(blow.hit);
    CHECK(blow.rolled);
    CHECK(blow.fullHitPoints == 10);
    CHECK(blow.damage == 4);
    CHECK_FALSE(blow.killed);
    CHECK(w.world.monsters()[0].hitPoints == 6);
    CHECK(w.world.monsters()[0].hostility == 4);
    CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Stunned);
    CHECK(w.world.monsters()[0].yaw == 1024); // facing the party, to the west
}

TEST_CASE("World makes the sound an event plays, from its place or the party's") {
    FakeMaps maps;
    std::vector<std::byte> bytes;
    addRecord(bytes, 5, 0, mm6r::data::EvtOp::PlaySound, {208, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
    addRecord(bytes, 5, 1, mm6r::data::EvtOp::PlaySound,
              {4, 0, 0, 0, 0xE8, 0x03, 0, 0, 0xF4, 0x01, 0, 0}); // 1000, 500
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {}});
    World world(maps, kTravel);
    world.setSounds(mm6Ruleset().sounds);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    (void)world.takeSounds();
    world.runEvent(5);
    const auto sounds = world.takeSounds();
    REQUIRE(sounds.size() == 2);
    CHECK(sounds[0].id == 208);
    CHECK_FALSE(sounds[0].at.has_value());
    CHECK(sounds[1].id == 4);
    REQUIRE(sounds[1].at.has_value());
    CHECK(sounds[1].at->x == 1000.0f);
    CHECK(sounds[1].at->y == 500.0f);
}

TEST_CASE("World: a character an event changes reacts, its sparks with the quest's sound") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    FakeMaps maps;
    std::vector<std::byte> bytes;
    addRecord(bytes, 5, 0, EvtOp::Add, {static_cast<int>(EvtVariable::MightBase), 2, 0, 0, 0});
    addRecord(bytes, 6, 0, EvtOp::Add, {static_cast<int>(EvtVariable::HitPoints), 2, 0, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {}});
    World world(maps, kTravel);
    world.setSounds(mm6Ruleset().sounds);
    world.setEventSparks(mm6Ruleset().portraits.eventSparks);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    (void)world.takeSounds();
    world.runEvent(5);
    const auto reactions = world.takeReactions();
    REQUIRE_FALSE(reactions.empty());
    CHECK(std::ranges::all_of(reactions, [](const auto& r) { return r.second == "baseValue"; }));
    const auto sounds = world.takeSounds();
    CHECK(sounds.size() == reactions.size());
    CHECK(std::ranges::all_of(sounds, [](const auto& s) { return s.id == 20001 && !s.at; }));
    CHECK(world.takeSparks().size() == reactions.size());
    world.runEvent(6); // hit points added: sparks and their sound, no reaction (found in the exe)
    CHECK(world.takeReactions().empty());
    CHECK(world.takeSounds().size() == world.takeSparks().size());
}

TEST_CASE("World sounds the decorations with a sound within hearing of the party") {
    FakeMaps maps;
    mm6r::data::BlvDecoration fire;
    fire.name = "campfire";
    fire.position = {1000, 0, 0};
    mm6r::data::BlvDecoration far = fire;
    far.position = {9000, 0, 0};
    mm6r::data::BlvDecoration well;
    well.name = "well";
    well.position = {500, 0, 0};
    maps.outdoorDecorations = {fire, far, well};
    const auto kinds = mm6r::data::DecorationList::parse(
        mm6r::test::decorationList({{.name = "campfire", .height = 50, .radius = 30, .sound = 4},
                                    {.name = "well", .height = 100, .radius = 60}}));
    REQUIRE(kinds.ok());
    maps.decorationKinds = kinds.value();
    World world(maps, kTravel);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.soundingDecorations().empty()); // without the rules
    world.setSounds(mm6Ruleset().sounds);
    const auto sounding = world.soundingDecorations();
    REQUIRE(sounding.size() == 1);
    CHECK(sounding[0].decoration == 0);
    CHECK(sounding[0].id == 4);
    CHECK(sounding[0].at.x == 1000.0f);
}

TEST_CASE("World sounds the party's footsteps of what it walks on, running or walking, and rests them") {
    const FakeMaps maps;
    World world(maps, kTravel);
    world.setSounds(mm6Ruleset().sounds);
    REQUIRE(world.enter("oute3.odm", {.position = {0.0f, 0.0f, 0.0f}, .yaw = 0.0f}).ok());
    REQUIRE(world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK_FALSE(world.footsteps().has_value()); // standing
    REQUIRE(world.step({.forward = 1.0f}, kMovement, 1.0f / 128.0f).ok());
    CHECK(world.footsteps() == 92u); // the tiles below the groups: dirt
    REQUIRE(world.step({.forward = 1.0f, .run = true}, kMovement, 1.0f / 128.0f).ok());
    CHECK(world.footsteps() == 53u); // running
    REQUIRE(world.step({.strafe = 1.0f, .run = true}, kMovement, 1.0f / 128.0f).ok());
    CHECK(world.footsteps() == 92u); // aside it walks
    REQUIRE(world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK_FALSE(world.footsteps().has_value());
    // They wait 64 ticks before they sound again.
    REQUIRE(world.step({.forward = 1.0f}, kMovement, 32.0f / 128.0f).ok());
    CHECK_FALSE(world.footsteps().has_value());
    REQUIRE(world.step({.forward = 1.0f}, kMovement, 33.0f / 128.0f).ok());
    CHECK(world.footsteps() == 92u);
}

TEST_CASE("World keeps the footsteps in the air near the ground, as on a hop down a slope") {
    const auto steps = [](float height) {
        const FakeMaps maps;
        World world(maps, kTravel);
        world.setSounds(mm6Ruleset().sounds);
        REQUIRE(world.enter("oute3.odm", {.position = {0.0f, 0.0f, height}, .yaw = 0.0f}).ok());
        REQUIRE(world.step({.forward = 1.0f}, kMovement, 1.0f / 128.0f).ok());
        REQUIRE(world.airborne());
        REQUIRE(world.step({.forward = 1.0f}, kMovement, 1.0f / 128.0f).ok());
        return world.footsteps();
    };
    CHECK(steps(20.0f) == 92u);             // within 32 of the ground: of the terrain under it, not wood
    CHECK_FALSE(steps(200.0f).has_value()); // falling
}

TEST_CASE("World sounds the footsteps of wood on a building's floor, and near above it") {
    const auto steps = [](float height) {
        FakeMaps maps;
        // A flat roof 100 above the terrain round the party.
        mm6r::data::OdmModel roof;
        roof.vertices = {{-2000, -2000, 100}, {2000, -2000, 100}, {2000, 2000, 100}, {-2000, 2000, 100}};
        mm6r::data::OdmFace top;
        top.vertices = {0, 1, 2, 3};
        top.normal = {0, 0, 65536};
        roof.faces = {top};
        maps.models = {roof};
        World world(maps, kTravel);
        world.setSounds(mm6Ruleset().sounds);
        REQUIRE(world.enter("oute3.odm", {.position = {0.0f, 0.0f, height}, .yaw = 0.0f}).ok());
        REQUIRE(world.step({.forward = 1.0f}, kMovement, 1.0f / 128.0f).ok());
        REQUIRE(world.step({.forward = 1.0f}, kMovement, 1.0f / 128.0f).ok());
        return world.footsteps();
    };
    CHECK(steps(100.0f) == 103u); // on it
    CHECK(steps(120.0f) == 103u); // a hop above it
}

TEST_CASE("World has a monster make its sounds of dmonlist.bin as it is struck and dies") {
    WanderingWorld w({300, 0, 0}, 4);
    w.world.setSounds(mm6Ruleset().sounds);
    const auto heard = [&w](std::uint32_t id) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        const auto sounds = w.world.takeSounds();
        const auto found = std::ranges::find(sounds, id, &World::Sound::id);
        if (found == sounds.end()) {
            return false;
        }
        CHECK(found->at.has_value());
        CHECK(found->at->x == doctest::Approx(placeOf(w.world.monsters()[0]).x));
        return true;
    };
    REQUIRE(strikeUntilHit(w, 4).hit);
    CHECK(heard(1002)); // stunned: its hit
    REQUIRE(strikeUntilHit(w, 100).killed);
    CHECK(heard(1001)); // dying: its death
}

TEST_CASE("World lets a monster struck dead fall and shares its experience") {
    WanderingWorld w({300, 0, 0}, 4);
    const auto blow = strikeUntilHit(w, 100);
    REQUIRE(blow.hit);
    CHECK(blow.killed);
    CHECK(blow.experience == 5);
    CHECK(w.world.monsters()[0].hitPoints == 0);
    CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Dying);
    // Four characters: 5 / 4 each.
    for (const auto& character : w.world.roster().characters) {
        CHECK(character.experience == 1);
    }
    // It falls for its pose's time, and lies dead; a dead one is not struck.
    for (int i = 0; i < 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Dead);
    CHECK_FALSE(strikeUntilHit(w, 100).reached);
}

namespace {

// Kills the monster of `w` and lets it fall dead.
void killMonster(WanderingWorld& w) {
    REQUIRE(strikeUntilHit(w, 100).killed);
    for (int i = 0; i < 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    REQUIRE(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Dead);
}

} // namespace

TEST_CASE("World::strikeAll strikes every monster; a strike without experience shares none") {
    WanderingWorld w({300, 0, 0}, 4);
    mm6r::game::World::Strike strike{.attack = 0,
                                     .damage = [](const mm6r::rules::Random&, int, int) { return 1000; },
                                     .missesWithCondition = false,
                                     .rollsHit = false,
                                     .resistance = std::nullopt};
    strike.experience = false;
    const mm6r::rules::CombatRules combat;
    CHECK(w.world.strikeAll(strike, combat, {}) == 1);
    CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Dying);
    for (const auto& character : w.world.roster().characters) {
        CHECK(character.experience == 0);
    }
    CHECK(w.world.strikeAll(strike, combat, {}) == 0);
}

TEST_CASE("World lets a strike of the undead only harm none but the undead, as the exe (Destroy Undead)") {
    mm6r::game::World::Strike strike{.attack = 0,
                                     .damage = [](const mm6r::rules::Random&, int, int) { return 1000; },
                                     .missesWithCondition = false,
                                     .rollsHit = false,
                                     .resistance = std::nullopt};
    strike.undeadOnly = true;
    const mm6r::rules::CombatRules combat;
    WanderingWorld living({300, 0, 0}, 4);
    const auto before = living.world.monsters()[0].hitPoints;
    (void)living.world.strikeAll(strike, combat, {});
    CHECK(living.world.monsters()[0].hitPoints == before);
    WanderingWorld undead({300, 0, 0}, 4, [](mm6r::rules::MonsterActRules& rules) { rules.undead = {1}; });
    (void)undead.world.strikeAll(strike, combat, {});
    CHECK(undead.world.monsterActs()[0].state == mm6r::game::MonsterState::Dying);
}

TEST_CASE("World::searchMonster searches a dead monster far away only with anyReach (Telekinesis)") {
    WanderingWorld w({300, 0, 0}, 4);
    killMonster(w);
    const mm6r::rules::CombatRules combat{.searchReach = 10.0f};
    CHECK_FALSE(w.world.searchMonster(0, combat).searched);
    CHECK(w.world.searchMonster(0, combat, true).searched);
}

TEST_CASE(
    "World::reanimate raises a dead monster, hostile as its kind, without treasure, with its death's sound") {
    WanderingWorld w({300, 0, 0}, 4);
    w.world.setSounds(mm6Ruleset().sounds);
    CHECK_FALSE(w.world.reanimate(0, 300)); // alive
    killMonster(w);
    (void)w.world.takeSounds();
    // Not enough for all its 10 hit points: it stays dead.
    CHECK_FALSE(w.world.reanimate(0, 9));
    CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Dead);
    CHECK(w.world.takeSounds().empty());
    // Enough and more: whole, no more.
    CHECK(w.world.reanimate(0, 300));
    CHECK(w.world.monsters()[0].hitPoints == 10);
    const auto heard = w.world.takeSounds();
    CHECK(std::ranges::any_of(heard, [](const auto& s) { return s.id == 1001 && s.at.has_value(); }));
    CHECK(w.world.monsters()[0].hostility == 4);
    CHECK(w.world.monsters()[0].bare);
    CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Summoned);
    // Rising, it is not dead to be raised again.
    CHECK_FALSE(w.world.reanimate(0, 300));
}

TEST_CASE("World lets the party shoot arrows that fly at a monster far off and strike it, as the exe") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({2000, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    int rolled = 0;
    w.world.shoot(
        0, Vec3(0.0f, 1.0f, 0.0f), 2, 1000,
        [&rolled](const mm6r::rules::Random&, int) {
            ++rolled;
            return 3;
        },
        rules.combat, rules.characters, kMovement);
    const auto missiles = w.world.missiles();
    REQUIRE(missiles.size() == 2);
    CHECK(missiles[0].kind == rules.combat.arrow);
    CHECK(missiles[0].shot != nullptr);
    CHECK(missiles[0].position.z == doctest::Approx(kMovement.height / 3.0f).epsilon(0.01));
    CHECK(missiles[1].position.z - missiles[0].position.z == doctest::Approx(rules.combat.arrowRise));
    CHECK(missiles[0].velocity.x > 0.0f);
    CHECK(rolled == 0); // rolled where they strike
    std::vector<World::ShotBlow> blows;
    for (int i = 0; i < 128 && blows.size() < 2; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        for (const auto& blow : w.world.takeShotBlows()) {
            blows.push_back(blow);
        }
    }
    REQUIRE(blows.size() == 2);
    for (const auto& blow : blows) {
        CHECK(blow.shooter == 0);
        CHECK(blow.monster == 0);
        CHECK(blow.blow.hit);
        CHECK_FALSE(blow.blow.reached);
    }
    CHECK(w.world.monsters()[0].hitPoints == 10 - (2 * 3));
    CHECK(w.world.monsters()[0].hostility == 4);
    CHECK(w.world.takeShotBlows().empty());
    // Without a monster it flies ahead and strikes nothing.
    w.world.shoot(
        std::nullopt, Vec3(0.0f, -1.0f, 0.0f), 1, 1000, [](const mm6r::rules::Random&, int) { return 3; },
        rules.combat, rules.characters, kMovement);
    REQUIRE_FALSE(w.world.missiles().empty());
    CHECK(w.world.missiles().back().velocity.y < 0.0f);
    for (int i = 0; i < 64; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(w.world.takeShotBlows().empty());
}

TEST_CASE("game: the treasure of the obelisks gives its gold once" * doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    world.setObjectRules(mm6Ruleset().objects);
    REQUIRE(world.enterAtStart("OutB3.Odm").ok());
    const auto before = world.roster().gold;
    world.runEvent(108);
    CHECK(world.roster().gold == before); // not all the obelisks read
    // The bits of the fourteen obelisks.
    std::set<std::int32_t> bits;
    for (std::int32_t bit = 361; bit <= 374; ++bit) {
        bits.insert(bit);
    }
    world.setQuestBits(bits);
    world.runEvent(108);
    const auto after = world.roster().gold + world.takeFoundGold();
    CHECK(after == before + 250000);
    CHECK(world.hasQuestBit(375));
    const auto now = world.roster().gold;
    world.runEvent(108);
    CHECK(world.roster().gold == now);
    CHECK(world.takeFoundGold() == 0);
}

TEST_CASE("World: the rules pass over a step of a map's event only when it is the command they name") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    constexpr int kGold = static_cast<int>(EvtVariable::Gold);
    constexpr int kBits = static_cast<int>(EvtVariable::QuestBits);
    for (const bool patched : {false, true}) {
        FakeMaps maps;
        // Step 1 gives 1000 gold; in the patched script a step that asks
        // for the bit stands there instead, and the gold is step 2.
        std::vector<std::byte> bytes;
        addRecord(bytes, 9, 0, EvtOp::Hint, {0});
        if (patched) {
            addRecord(bytes, 9, 1, EvtOp::Compare, {kBits, 5, 0, 0, 0, 3});
            addRecord(bytes, 9, 2, EvtOp::Add, {kGold, 0xE8, 3, 0, 0});
            addRecord(bytes, 9, 3, EvtOp::Exit, {0});
        } else {
            addRecord(bytes, 9, 1, EvtOp::Add, {kGold, 0xE8, 3, 0, 0});
            addRecord(bytes, 9, 2, EvtOp::Exit, {0});
        }
        maps.scripts.emplace_back(
            "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                           .strings = {"Rock"}});
        World world(maps, kTravel);
        REQUIRE(world.enter("oute3.odm", {}).ok());
        mm6r::rules::ObjectRules rules;
        rules.skippedSteps = {{.map = "oute3.odm",
                               .event = 9,
                               .step = 1,
                               .op = static_cast<int>(EvtOp::Add),
                               .variable = kBits,
                               .value = 5}};
        world.setObjectRules(rules);
        world.setQuestBits({5});
        const auto before = world.roster().gold + world.takeFoundGold();
        world.runEvent(9);
        CHECK(world.roster().gold + world.takeFoundGold() == before);
    }
}

TEST_CASE("World: an arrow that explodes strikes every monster about, and not the party, as the exe") {
    const auto& rules = mm6Ruleset();
    for (const bool explodes : {false, true}) {
        WanderingWorld w({1000, 0, 0}, 0);
        w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
        int kind = 0;
        w.world.shoot(
            0, Vec3(1.0f, 0.0f, 0.0f), 1, 100000,
            [&kind](const mm6r::rules::Random&, int of) {
                kind = of;
                return 1;
            },
            rules.combat, rules.characters, kMovement, {}, std::nullopt, explodes);
        const auto& strike = w.world.missiles().back().shot->strike;
        CHECK(strike.area == (explodes ? 512.0f : 0.0f));
        CHECK(strike.burst == (explodes ? 1051 : 0));
        std::size_t blows = 0;
        for (int i = 0; i < 256 && blows == 0; ++i) {
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
            blows += w.world.takeShotBlows().size();
        }
        CHECK(blows == 1); // once, though it met it
        CHECK(kind == w.world.monsters()[0].kind);
        CHECK(w.world.takePartyBursts().empty());
    }
}

TEST_CASE("World: a shot's band is the low byte of the distance to its target, as the exe") {
    const auto& rules = mm6Ruleset();
    const auto shotAt = [&rules](std::int16_t x, bool target) {
        WanderingWorld w({x, 0, 0}, 0);
        w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
        // The arrow leaves as high as the point it is aimed at.
        auto combat = rules.combat;
        combat.arrowHeight = 0.0f;
        combat.aimHeight = 0.0f;
        w.world.shoot(
            target ? std::optional<std::size_t>(0) : std::nullopt, Vec3(1.0f, 0.0f, 0.0f), 1, 7,
            [](const mm6r::rules::Random&, int) { return 3; }, combat, rules.characters, kMovement, {}, 5);
        const auto& strike = w.world.missiles().back().shot->strike;
        return std::pair{strike.band, strike.attack};
    };
    CHECK(shotAt(1027, true) == std::pair{3, 7});
    CHECK(shotAt(1226, true) == std::pair{202, 7});
    CHECK(shotAt(1024, true) == std::pair{0, 5}); // of band 0 with the attack hand to hand
    CHECK(shotAt(1024, false) == std::pair{0, 7});
    // A steady one is of no harder band.
    WanderingWorld w({1027, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    World::Strike strike{.attack = 7};
    strike.steady = true;
    REQUIRE(w.world.castMissile(520, 0, Vec3(1.0f, 0.0f, 0.0f), 0.5f, strike, rules.combat, rules.characters,
                                kMovement));
    CHECK(w.world.missiles().back().shot->strike.band == 0);
    CHECK(w.world.missiles().back().shot->strike.attack == 7);
}

TEST_CASE("World aims a shot with no target from where it starts at what the eye looks at, not beside it") {
    WanderingWorld w({2000, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    // Below the top of the monster (150 tall), so that the look meets it.
    const Vec3 eye(0.0f, 0.0f, 100.0f);
    // At the monster ahead: from a quarter of the party's height up to the
    // eye's height where the look meets it (its near side, 30 short of 2000).
    const Vec3 at = w.world.aimAhead(eye, Vec3(1.0f, 0.0f, 0.0f), 0.25f, kMovement);
    CHECK(glm::length(at) == doctest::Approx(1.0f));
    const float rise = 100.0f - (0.25f * kMovement.height);
    CHECK(at.z / at.x == doctest::Approx(rise / 1970.0f).epsilon(0.01));
    // At nothing: far along the look, near enough level.
    const Vec3 far = w.world.aimAhead(eye, Vec3(0.0f, 1.0f, 0.0f), 0.25f, kMovement);
    CHECK(far.y == doctest::Approx(1.0f));
    CHECK(far.z > 0.0f);
    CHECK(far.z < 0.001f);
}

TEST_CASE("World lets the party cast a missile that strikes a monster as a spell's does, as the exe") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({2000, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    // Cursed, the caster's missile is not missed for it, and a spell that
    // need not hit strikes whatever the monster's armor.
    w.world.roster().characters.at(0).conditions.at(0) = 1;
    int seen = -1;
    CHECK_FALSE(w.world.castMissile(1234, 0, Vec3(1.0f, 0.0f, 0.0f), 0.5f, {}, rules.combat, rules.characters,
                                    kMovement)); // no such object
    REQUIRE(w.world.castMissile(520, 0, Vec3(0.0f, 1.0f, 0.0f), 0.5f,
                                {.attack = 0,
                                 .damage =
                                     [&seen](const mm6r::rules::Random&, int hitPoints, int) {
                                         seen = hitPoints;
                                         return 4;
                                     },
                                 .missesWithCondition = false,
                                 .rollsHit = false,
                                 .resistance = std::nullopt},
                                rules.combat, rules.characters, kMovement));
    REQUIRE(w.world.missiles().size() == 1);
    CHECK(w.world.missiles()[0].kind == 520);
    CHECK(w.world.missiles()[0].position.z == doctest::Approx(kMovement.height / 2.0f).epsilon(0.01));
    CHECK(w.world.missiles()[0].velocity.x > 0.0f); // at the monster, not ahead
    std::vector<World::ShotBlow> blows;
    for (int i = 0; i < 128 && blows.empty(); ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        blows = w.world.takeShotBlows();
    }
    REQUIRE(blows.size() == 1);
    CHECK(blows[0].blow.hit);
    CHECK(blows[0].blow.damage == 4);
    CHECK(seen == 10); // the monster's hit points as it was struck
    CHECK(w.world.monsters()[0].hitPoints == 6);
}

TEST_CASE(
    "World lets a spell's missile that runs out of life sound and burst as one that strikes, as the exe") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({2000, 0, 0}, 0);
    w.world.setSounds(rules.sounds);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    World::Strike strike{.attack = 0,
                         .damage = [](const mm6r::rules::Random&, int, int) { return 4; },
                         .missesWithCondition = false,
                         .rollsHit = false,
                         .resistance = std::nullopt};
    strike.hitSound = 10031;
    // Away from the monster: nothing met before its life runs out.
    REQUIRE(w.world.castMissile(1030, std::nullopt, Vec3(-1.0f, 0.0f, 0.0f), 0.5f, strike, rules.combat,
                                rules.characters, kMovement));
    (void)w.world.takeSounds();
    bool sounded = false;
    bool burst = false;
    for (int i = 0; i < 128 && !burst; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        for (const auto& sound : w.world.takeSounds()) {
            sounded = sounded || (sound.id == 10031 && sound.at.has_value());
        }
        burst =
            std::ranges::any_of(w.world.missiles(), [](const auto& m) { return m.kind == 1031 && m.burst; });
    }
    CHECK(sounded);
    CHECK(burst);
}

TEST_CASE("World lets a spell's missile that lays a spell go without a sound but on the monster it holds, as "
          "the exe") {
    const auto& rules = mm6Ruleset();
    World::Strike strike{.attack = 0,
                         .damage = [](const mm6r::rules::Random&, int, int) { return 0; },
                         .missesWithCondition = false,
                         .rollsHit = false,
                         .resistance = std::nullopt}; // no resistance: it never holds
    strike.hitSound = 13081;
    strike.hold = World::Strike::Hold{.slot = 0, .ticks = 128, .power = 0, .mastery = 1};
    const auto quiet = [&](WanderingWorld& w, Vec3 ahead) {
        w.world.setSounds(rules.sounds);
        w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
        REQUIRE(w.world.castMissile(1030, std::nullopt, ahead, 0.5f, strike, rules.combat, rules.characters,
                                    kMovement));
        (void)w.world.takeSounds();
        bool sounded = false;
        for (int i = 0; i < 256 && !w.world.missiles().empty(); ++i) {
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
            for (const auto& sound : w.world.takeSounds()) {
                sounded = sounded || sound.id == 13081;
            }
        }
        CHECK_FALSE(sounded);
        CHECK(w.world.missiles().empty()); // no burst left
    };
    WanderingWorld away({2000, 0, 0}, 0);
    quiet(away, Vec3(-1.0f, 0.0f, 0.0f)); // its life runs out
    WanderingWorld near({300, 0, 0}, 0);
    quiet(near, Vec3(1.0f, 0.0f, 0.0f)); // the monster shrugs it off
}

TEST_CASE("World shatters Ice Blast where it strikes into seven pieces round it, level, as the exe") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({2000, 0, 0}, 0, standsStill);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    REQUIRE(w.world.castMissile(3090, 0, Vec3(1.0f, 0.0f, 0.0f), 0.5f,
                                {.attack = 0,
                                 .damage = [](const mm6r::rules::Random&, int, int) { return 4; },
                                 .missesWithCondition = false,
                                 .rollsHit = false,
                                 .resistance = std::nullopt},
                                rules.combat, rules.characters, kMovement));
    std::vector<World::ShotBlow> blows;
    for (int i = 0; i < 512 && std::ranges::none_of(
                                   w.world.missiles(), [](const auto& m) { return m.kind == 3092; });
         ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        for (const auto& blow : w.world.takeShotBlows()) {
            blows.push_back(blow);
        }
    }
    CHECK(blows.empty()); // the blast itself strikes nothing
    std::vector<float> ways;
    for (const auto& m : w.world.missiles()) {
        CHECK(m.kind != 3090);
        if (m.kind == 3092) {
            CHECK(m.velocity.z == doctest::Approx(0.0f));
            CHECK(glm::length(m.velocity) == doctest::Approx(1000.0f));
            CHECK(m.shot != nullptr);
            ways.push_back(std::atan2(m.velocity.y, m.velocity.x));
        }
    }
    REQUIRE(ways.size() == 7);
    // From 45 degrees round from the way it flew (east), every 45: none ahead.
    for (std::size_t i = 0; i < ways.size(); ++i) {
        const float expected = std::numbers::pi_v<float> / 4.0f * static_cast<float>(i + 1);
        CHECK(std::cos(ways[i]) == doctest::Approx(std::cos(expected)).epsilon(0.01));
        CHECK(std::sin(ways[i]) == doctest::Approx(std::sin(expected)).epsilon(0.01));
    }
    // The pieces begin in the monster struck: they strike it.
    for (int i = 0; i < 8; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        for (const auto& blow : w.world.takeShotBlows()) {
            blows.push_back(blow);
        }
    }
    CHECK_FALSE(blows.empty());
}

TEST_CASE("World lets the party cast a missile that bursts on the monster it meets (Fireball)") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({2000, 0, 0}, 0, standsStill);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    const auto cast = [&w, &rules](bool meets) {
        return w.world.castMissile(520, 0, Vec3(0.0f, 1.0f, 0.0f), 0.5f,
                                   {.attack = 0,
                                    .damage = [](const mm6r::rules::Random&, int, int) { return 4; },
                                    .missesWithCondition = false,
                                    .rollsHit = false,
                                    .resistance = std::nullopt,
                                    .area = 512.0f,
                                    .sight = 50.0f,
                                    .meets = meets},
                                   rules.combat, rules.characters, kMovement);
    };
    REQUIRE(cast(true));
    CHECK(w.world.takePartyBursts().empty());
    std::vector<World::ShotBlow> blows;
    for (int i = 0; i < 128 && blows.empty(); ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        blows = w.world.takeShotBlows();
    }
    REQUIRE(blows.size() == 1);
    CHECK(blows[0].blow.damage == 4);
    CHECK(w.world.missiles()[0].burst);
    CHECK(w.world.missiles()[0].position.x < 2000.0f);
    CHECK(w.world.takePartyBursts().empty()); // far from the party
}

TEST_CASE("World tells of a burst of the party's spell that reached it (read from the exe)") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({300, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    REQUIRE(w.world.castMissile(520, 0, Vec3(0.0f, 1.0f, 0.0f), 0.5f,
                                {.attack = 0,
                                 .damage = [](const mm6r::rules::Random&, int, int) { return 4; },
                                 .missesWithCondition = false,
                                 .rollsHit = false,
                                 .resistance = std::nullopt,
                                 .area = 512.0f,
                                 .sight = 50.0f,
                                 .meets = true,
                                 .partyRadius = 32.0f,
                                 .harmKind = 2},
                                rules.combat, rules.characters, kMovement));
    std::vector<World::PartyBurst> bursts;
    for (int i = 0; i < 128 && bursts.empty(); ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        bursts = w.world.takePartyBursts();
    }
    REQUIRE(bursts.size() == 1);
    CHECK(bursts[0].strike.harmKind == 2);
}

TEST_CASE(
    "World lets the party cast a fan of missiles across the way it faces, or about the monster aimed at") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({2000, 0, 400}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    constexpr float kArc = 1.0f;
    const World::Strike strike{.attack = 0,
                               .damage = [](const mm6r::rules::Random&, int, int) { return 1; },
                               .missesWithCondition = false,
                               .rollsHit = false,
                               .resistance = std::nullopt};
    CHECK_FALSE(w.world.castFan(1234, 0, Vec3(1.0f, 0.0f, 0.0f), 0.5f, 3, kArc, false, strike, rules.combat,
                                rules.characters, kMovement)); // no such object
    // None aimed at: level, as the party faces, across the arc evenly, the
    // middle ahead.
    REQUIRE(w.world.castFan(520, std::nullopt, Vec3(1.0f, 0.0f, 0.0f), 0.5f, 3, kArc, false, strike,
                            rules.combat, rules.characters, kMovement));
    REQUIRE(w.world.missiles().size() == 3);
    const auto turn = [&w](std::size_t i) {
        const Vec3 v = w.world.missiles()[i].velocity;
        return std::atan2(v.y, v.x);
    };
    CHECK(turn(0) == doctest::Approx(-kArc / 2.0f));
    CHECK(turn(1) == doctest::Approx(0.0f));
    CHECK(turn(2) == doctest::Approx(kArc / 2.0f));
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(w.world.missiles()[i].velocity.z == doctest::Approx(0.0f));
        CHECK(w.world.missiles()[i].position.z == doctest::Approx(kMovement.height / 2.0f).epsilon(0.01));
    }
    // Aimed at the monster, east, the party facing north: about the monster
    // (the user's design: the most the spell can take in), rising to it
    // where asked, else level.
    REQUIRE(w.world.castFan(520, 0, Vec3(0.0f, 1.0f, 0.0f), 0.5f, 5, kArc, true, strike, rules.combat,
                            rules.characters, kMovement));
    REQUIRE(w.world.missiles().size() == 8);
    CHECK(turn(3) == doctest::Approx(0.0f - (kArc / 2.0f)));
    CHECK(turn(5) == doctest::Approx(0.0f).epsilon(0.001));
    for (std::size_t i = 3; i < 8; ++i) {
        CHECK(w.world.missiles()[i].velocity.z > 0.0f);
    }
    REQUIRE(w.world.castFan(520, 0, Vec3(0.0f, 1.0f, 0.0f), 0.5f, 3, kArc, false, strike, rules.combat,
                            rules.characters, kMovement));
    REQUIRE(w.world.missiles().size() == 11);
    CHECK(turn(9) == doctest::Approx(0.0f).epsilon(0.001));
    CHECK(w.world.missiles()[9].velocity.z == doctest::Approx(0.0f));
}

TEST_CASE("World lets the party strike the monsters near it at once, a burst on each, as the exe") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({300, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    CHECK(w.world.monstersWithin(200.0f).empty());
    const auto near = w.world.monstersWithin(512.0f);
    REQUIRE(near.size() == 1);
    CHECK(near[0] == 0);
    const World::Strike strike{.attack = 0,
                               .damage = [](const mm6r::rules::Random&, int, int) { return 4; },
                               .missesWithCondition = false,
                               .rollsHit = false,
                               .resistance = std::nullopt};
    CHECK(w.world.strikeArea(near, 521, strike, rules.combat, rules.characters) == 1);
    REQUIRE(w.world.missiles().size() == 1);
    CHECK(w.world.missiles()[0].kind == 521);
    CHECK(w.world.missiles()[0].burst);
    CHECK(w.world.missiles()[0].position.x == doctest::Approx(300.0f));
    CHECK(w.world.missiles()[0].on == std::optional<std::size_t>{0}); // the monster it stands on
    const auto bursts = w.world.takeAreaBursts();
    REQUIRE(bursts.size() == 1);
    CHECK(bursts[0].object == 521);
    CHECK(bursts[0].monster == 0);
    CHECK(w.world.takeAreaBursts().empty());
    const auto blows = w.world.takeShotBlows();
    REQUIRE(blows.size() == 1);
    CHECK(blows[0].blow.hit);
    CHECK(blows[0].blow.damage == 4);
    CHECK(w.world.monsters()[0].hitPoints == 6);
}

TEST_CASE("World lets an area strike stand no burst on a monster it does nothing to (the user's wish)") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({300, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    const auto near = w.world.monstersWithin(512.0f);
    REQUIRE(near.size() == 1);
    const World::Strike strike{.attack = 0,
                               .damage = [](const mm6r::rules::Random&, int, int) { return 0; },
                               .missesWithCondition = false,
                               .rollsHit = false,
                               .resistance = std::nullopt};
    CHECK(w.world.strikeArea(near, 521, strike, rules.combat, rules.characters) == 1);
    CHECK(w.world.missiles().empty());
    CHECK(w.world.takeAreaBursts().empty());
    CHECK(w.world.takeShotBlows().size() == 1);
}

TEST_CASE("World lays one of a strike's spells picked for each monster it takes hold of") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({300, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    const auto near = w.world.monstersWithin(512.0f);
    REQUIRE(near.size() == 1);
    const auto slow = rules.monsterActs.spellSlots.at("slow");
    int picked = 0;
    World::Strike strike{.attack = 0,
                         .damage = [](const mm6r::rules::Random&, int, int) { return 1; },
                         .missesWithCondition = false,
                         .rollsHit = false,
                         .resistance = std::size_t{0}};
    strike.pickCurse = [slow, &picked](const mm6r::rules::Random&) {
        ++picked;
        return World::Strike::Curse{.hold = {.slot = slow, .ticks = 1000, .power = 2, .mastery = 1}};
    };
    CHECK(w.world.strikeArea(near, 0, strike, rules.combat, rules.characters) == 1);
    CHECK(picked == 1);
    CHECK(w.world.spellOn(0, "slow"));
    CHECK(w.world.missiles().empty()); // no burst
}

TEST_CASE("World lets a shrunk monster sound higher, by the spell's power, as the exe") {
    const auto& rules = mm6Ruleset();
    for (const auto& [power, pitch] : {std::pair{0, 1.0f}, std::pair{2, 1.5f}, std::pair{3, 2.0f},
                                       std::pair{4, 2.5f}, std::pair{9, 2.5f}}) {
        CAPTURE(power);
        WanderingWorld w({300, 0, 0}, 0);
        w.world.setSounds(rules.sounds);
        w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
        World::Strike strike{.attack = 0,
                             .damage = [](const mm6r::rules::Random&, int, int) { return 1; },
                             .missesWithCondition = false,
                             .rollsHit = false,
                             .resistance = std::size_t{0}};
        if (power > 0) {
            strike.hold = World::Strike::Hold{.slot = rules.monsterActs.spellSlots.at("shrink"),
                                              .ticks = 1000,
                                              .power = power,
                                              .mastery = 1};
        }
        const std::array<std::size_t, 1> first{0};
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        (void)w.world.takeSounds();
        REQUIRE(w.world.strikeArea(first, 0, strike, rules.combat, rules.characters) == 1);
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        const auto sounds = w.world.takeSounds();
        const auto hit = std::ranges::find(sounds, 1002U, &World::Sound::id); // it flinches
        REQUIRE(hit != sounds.end());
        CHECK(hit->pitch == doctest::Approx(pitch));
    }
}

TEST_CASE("World lays a picked curse after the harm, on one left alive") {
    const auto& rules = mm6Ruleset();
    const auto strikeFirst = [&rules](World& world, const World::Strike& strike) {
        const std::array<std::size_t, 1> first{0};
        REQUIRE(world.strikeArea(first, 0, strike, rules.combat, rules.characters) == 1);
        const auto blows = world.takeShotBlows();
        REQUIRE(blows.size() == 1);
        return blows[0].blow;
    };
    for (const char* curse : {"charm", "fear", "stone"}) {
        CAPTURE(curse);
        WanderingWorld w({300, 0, 0}, 0);
        w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
        const auto slot = rules.monsterActs.spellSlots.at(curse);
        const int before = w.world.monsters()[0].hitPoints;
        int picked = 0;
        int harm = 1;
        World::Strike strike{.attack = 0,
                             .damage = [&harm](const mm6r::rules::Random&, int, int) { return harm; },
                             .missesWithCondition = false,
                             .rollsHit = false,
                             .resistance = std::size_t{0}};
        strike.pickCurse = [slot, &picked](const mm6r::rules::Random&) {
            ++picked;
            return World::Strike::Curse{.hold = {.slot = slot, .ticks = 1000, .power = 2, .mastery = 1}};
        };
        const auto blow = strikeFirst(w.world, strike);
        CHECK(blow.damage == 1); // stone did not stop it
        CHECK(blow.held);
        CHECK(w.world.monsters()[0].hitPoints == before - 1);
        CHECK(w.world.spellOn(0, curse)); // the harm did not break it
        CHECK(picked == 1);
    }
    // None on one it kills; a stun lays no spell.
    WanderingWorld w({300, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    int harm = 0;
    int picked = 0;
    World::Strike strike{.attack = 0,
                         .damage = [&harm](const mm6r::rules::Random&, int, int) { return harm; },
                         .missesWithCondition = false,
                         .rollsHit = false,
                         .resistance = std::size_t{0}};
    strike.pickCurse = [&picked](const mm6r::rules::Random&) {
        ++picked;
        return World::Strike::Curse{.stun = 20};
    };
    CHECK(strikeFirst(w.world, strike).held);
    CHECK(picked == 1);
    for (const auto& [name, slot] : rules.monsterActs.spellSlots) {
        CAPTURE(name);
        CHECK_FALSE(w.world.spellOn(0, name));
    }
    harm = 10000;
    CHECK(strikeFirst(w.world, strike).killed);
    CHECK(picked == 1);
}

TEST_CASE("World gives an outdoor map its sky, as the exe, and the fog of its weather, kept in a save") {
    FakeMaps maps;
    World world(maps, kTravel);
    mm6r::rules::WeatherRules weather = mm6Ruleset().weather;
    world.setWeather(&weather);
    world.setFirstSky("sky01");
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.sky() == "sky01"); // the first visit
    // The fog is the weather's: an hour at a time till some lies.
    bool fogged = false;
    for (int hour = 0; hour < 24 * 400 && !fogged; ++hour) {
        world.wait(60);
        const auto now = world.weatherNow();
        CHECK(world.fog() == mm6r::rules::fogAt(weather, now.fog));
        fogged = world.fog().has_value();
    }
    REQUIRE(fogged);
    // It is in the map's state a save keeps, where the original reads it.
    const auto files = world.exportMaps();
    const auto ddm = std::ranges::find_if(files, [](const auto& file) { return file.name == "oute3.ddm"; });
    REQUIRE(ddm != files.end());
    const auto kept = mm6r::data::mapFog(mm6r::data::parseDdm(ddm->bytes, "oute3.ddm").value().time);
    CHECK(kept.on());
    CHECK(kept.start == world.fog()->start);
    CHECK(kept.end == world.fog()->end);
    // None where it never is: indoors.
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(world.sky().empty());
    CHECK_FALSE(world.fog().has_value());
    // Back on another day of the month: a sky drawn of the rules'.
    world.wait(mm6r::game::GameClock::kMinutesPerDay / 2);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    const auto sky = world.sky();
    CHECK(sky.starts_with("sky"));
    CHECK(sky.size() == 5);
    // Our own weather: by the climate of the ground (the test's map is all
    // of tile set 0), the same for the same seed and time; snow by the script.
    world.setWeatherSeed(11);
    const auto now = world.weatherNow();
    std::vector<float> temperate(weather.climates.size(), 0.0f);
    temperate[mm6r::rules::climateOf(weather, 0).value()] = 1.0f;
    const auto expected = mm6r::rules::weatherAt(weather, temperate, 11, "oute3.odm",
                                                 static_cast<double>(world.clock().ticks()) /
                                                     (mm6r::game::GameClock::kTicksPerMinute * 60.0));
    CHECK(now.cover == doctest::Approx(expected.cover));
    CHECK(now.rain == doctest::Approx(expected.rain));
    CHECK_FALSE(now.snow);
}

TEST_CASE("World lets the party rain meteors that burst about where they fall, as the exe") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({1000, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    const World::Strike strike{.attack = 0,
                               .damage = [](const mm6r::rules::Random&, int, int) { return 3; },
                               .missesWithCondition = false,
                               .rollsHit = false,
                               .resistance = std::nullopt,
                               .area = 512.0f,
                               .sight = 50.0f};
    const World::Shower shower{
        .count = 4, .ahead = 2048.0f, .rise = 2500.0f, .riseRoll = 1000, .spread = 512};
    CHECK_FALSE(w.world.castShower(1234, 0, Vec3(1.0f, 0.0f, 0.0f), shower, strike, rules.combat,
                                   rules.characters)); // no such object
    // Onto the monster's feet: the first straight down, high over it.
    REQUIRE(
        w.world.castShower(1080, 0, Vec3(0.0f, 1.0f, 0.0f), shower, strike, rules.combat, rules.characters));
    REQUIRE(w.world.missiles().size() == 4);
    const auto& first = w.world.missiles()[0];
    CHECK(first.position.x == doctest::Approx(1000.0f));
    CHECK(first.position.z >= 2500.0f);
    CHECK(first.position.z < 3500.0f);
    CHECK(first.velocity.x == doctest::Approx(0.0f));
    CHECK(first.velocity.z == doctest::Approx(-1000.0f));
    for (const auto& meteor : w.world.missiles()) {
        CHECK(meteor.velocity.z < 0.0f);
    }
    // They pass the monster and burst on the ground about it, each striking it.
    std::size_t struck = 0;
    for (int i = 0; i < 128 * 6 && w.world.monsters()[0].hitPoints > 0; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        struck += w.world.takeShotBlows().size();
    }
    CHECK(struck >= 1);
    CHECK(w.world.monsters()[0].hitPoints < 10);
    // Without a target, ahead of the party at its height.
    WanderingWorld far({9000, 0, 0}, 0);
    far.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    REQUIRE(far.world.castShower(1080, std::nullopt, Vec3(0.0f, 1.0f, 0.5f), shower, strike, rules.combat,
                                 rules.characters));
    CHECK(far.world.missiles()[0].position.x == doctest::Approx(0.0f));
    CHECK(far.world.missiles()[0].position.y == doctest::Approx(2048.0f));
}

TEST_CASE("World raises Armageddon's rocks about the party, straight up off the ground, as the exe") {
    WanderingWorld w({300, 0, 0}, 0);
    w.world.placeParty({.position = {100.0f, -200.0f, 0.0f}});
    const World::Rocks rocks{
        .object = 4070, .count = 50, .spread = 2048, .above = 16.0f, .speed = 500, .speedRoll = 500};
    w.world.raiseRocks(rocks);
    REQUIRE(w.world.missiles().size() == 50);
    const auto* land = w.world.outdoor();
    REQUIRE(land != nullptr);
    float least = 1e9f;
    float most = 0.0f;
    for (const auto& rock : w.world.missiles()) {
        CHECK(rock.kind == 4070);
        CHECK(rock.position.x >= 100.0f - 2048.0f);
        CHECK(rock.position.x < 100.0f + 2048.0f);
        CHECK(rock.position.y >= -200.0f - 2048.0f);
        CHECK(rock.position.y < -200.0f + 2048.0f);
        CHECK(rock.position.z ==
              doctest::Approx(mm6r::game::terrainHeight(land->geometry, rock.position) + 16.0f));
        CHECK(rock.velocity.x == doctest::Approx(0.0f));
        CHECK(rock.velocity.y == doctest::Approx(0.0f));
        CHECK(rock.velocity.z >= 500.0f);
        CHECK(rock.velocity.z < 1000.0f);
        CHECK_FALSE(rock.shot); // they harm no one: the quake does
        least = std::min(least, rock.velocity.z);
        most = std::max(most, rock.velocity.z);
    }
    CHECK(most > least);
    // None of an object not in the data.
    WanderingWorld none({300, 0, 0}, 0);
    none.world.raiseRocks(
        {.object = 1234, .count = 5, .spread = 10, .above = 0.0f, .speed = 1, .speedRoll = 1});
    CHECK(none.world.missiles().empty());
}

TEST_CASE("World has a meteor glance off a monster it meets, the monster flinching unhurt, as the exe") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({1000, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    const World::Strike strike{.attack = 0,
                               .damage = [](const mm6r::rules::Random&, int, int) { return 3; },
                               .missesWithCondition = false,
                               .rollsHit = false,
                               .resistance = std::nullopt,
                               .area = 512.0f,
                               .sight = 50.0f};
    // Low over it, so that it falls on it before it wanders away.
    const World::Shower shower{.count = 1, .ahead = 2048.0f, .rise = 300.0f, .riseRoll = 1, .spread = 512};
    REQUIRE(
        w.world.castShower(1080, 0, Vec3(0.0f, 1.0f, 0.0f), shower, strike, rules.combat, rules.characters));
    const int whole = w.world.monsters()[0].hitPoints;
    REQUIRE(w.world.missiles().size() == 1);
    bool glanced = false;
    for (int i = 0; i < 128 * 6 && !w.world.missiles().empty(); ++i) {
        const Vec3 before = w.world.missiles()[0].velocity;
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        if (!glanced && w.world.monsterActs()[0].state == mm6r::game::MonsterState::Stunned) {
            glanced = true;
            CHECK(w.world.takeShotBlows().empty());
            CHECK(w.world.monsters()[0].hitPoints == whole);
            REQUIRE(w.world.missiles().size() == 1); // flying on
            CHECK(glm::length(w.world.missiles()[0].velocity) < glm::length(before));
        }
        (void)w.world.takeShotBlows();
    }
    CHECK(glanced);
    CHECK(w.world.missiles().empty()); // burst on the ground at last
}

TEST_CASE("World lets the party search a dead monster near it: its gold, and the body is gone") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({300, 0, 0}, 4, {}, {}, 1, "0", "3D1");
    // Alive: nothing.
    CHECK_FALSE(w.world.searchMonster(0, rules.combat).searched);
    killMonster(w);
    // Far: nothing.
    w.world.placeParty({.position = {2000.0f, 0.0f, 0.0f}});
    CHECK_FALSE(w.world.searchMonster(0, rules.combat).searched);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    const auto loot = w.world.searchMonster(0, rules.combat);
    CHECK(loot.searched);
    CHECK(loot.gold == 3);
    CHECK_FALSE(loot.item.has_value());
    CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Removed);
    CHECK_FALSE(w.world.searchMonster(0, rules.combat).searched);
}

TEST_CASE("World lets the party walk through the dead and search them with the trigger, as the exe") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({300, 0, 0}, 4, {}, {}, 1, "0", "3D1");
    // Alive it stands in the way.
    REQUIRE(w.world.collider().movers().size() == 1);
    // The trigger leaves a monster alive be.
    std::vector<std::size_t> searched;
    const World::TriggerView east{
        .eye = {0.0f, 0.0f, 100.0f}, .forward = {1.0f, 0.0f, 0.0f}, .searchDead = [&](std::size_t m) {
            searched.push_back(m);
            return w.world.searchMonster(m, rules.combat).searched;
        }};
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    CHECK_FALSE(w.world.actNearest(east, 512.0f));
    CHECK(searched.empty());
    killMonster(w);
    CHECK(w.world.collider().movers().empty());
    // Dead, the trigger searches it.
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    CHECK(w.world.actNearest(east, 512.0f));
    CHECK(searched == std::vector<std::size_t>{0});
    CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Removed);
    CHECK_FALSE(w.world.actNearest(east, 512.0f));
}

TEST_CASE("World lays gold and items at the points of items as a map is made, and keeps them") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    // Forty points of level 1, and one of a monster.
    for (std::int32_t i = 0; i < 40; ++i) {
        maps.indoorMap.geometry.spawns.push_back(
            {.position = {100 + (i * 5), 0, 0}, .radius = 32, .kind = 2, .index = 1, .attributes = 0});
    }
    maps.indoorMap.geometry.spawns.push_back(
        {.position = {500, 0, 0}, .radius = 32, .kind = 3, .index = 1, .attributes = 0});
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("42\tbow1\tLongbow\t100\tMissile\t\t\t\t\t\tBow\t12\r\n"
                                    "197\tgold1\tGold\t0\tGold\t\t\t\t\t\tGold\t12\r\n",
                                    "ITEMS.TXT")
            .value());
    maps.objectKinds = objectKind(12);
    maps.bonusTables.random.items = {{.number = 42, .chance = {7, 0, 0, 0, 0, 0}}};
    World world(maps, kTravel);
    world.setMonsterSpawn({.rules = mm6Ruleset().spawn,
                           .mapOf = [](std::string_view) { return nullptr; },
                           .kinds = nullptr,
                           .list = nullptr,
                           .sectorOf = {}});
    world.setChestRules(
        mm6r::rules::loadChestRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json").value());
    world.setTreasureGold({.levels = {{.least = 50, .most = 100, .item = 197}}});
    std::map<int, mm6r::rules::ItemKind> kinds;
    for (int kind = 20; kind <= 43; ++kind) {
        kinds[kind] = {.equip = {"Missile"}, .skills = {}};
    }
    world.setItemKinds(std::move(kinds));
    REQUIRE(world.enter("d01.blv", {}).ok());
    const auto lying = world.groundItems();
    const auto gold = std::ranges::count_if(lying, [](const auto& one) {
        return one.item.number == 197 && one.item.special >= 50 && one.item.special <= 100;
    });
    const auto bows = std::ranges::count_if(lying, [](const auto& one) { return one.item.number == 42; });
    CHECK(gold > 0);
    CHECK(bows > 0);
    CHECK(std::cmp_equal(gold + bows, lying.size()));
    CHECK(lying.size() < 40); // some hold nothing

    // Away and back: the same lie there, no more.
    const auto before = lying.size();
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.groundItems().empty());
    REQUIRE(world.enter("d01.blv", {}).ok());
    CHECK(world.groundItems().size() == before);
}

TEST_CASE("World lets the trigger held search the dead one after another, a body hiding nothing") {
    const auto& rules = mm6Ruleset();
    // Two east of the party, at 300 and 500: the far one lies behind the near.
    WanderingWorld w(
        {300, 0, 0}, 4, {}, [](mm6r::data::OdmMap& land) { land.spawns[1].position = {500, 0, 0}; }, 2, "0",
        "3D1");
    w.world.placeParty({.position = {400.0f, 0.0f, 0.0f}});
    for (std::size_t m = 0; m < 2; ++m) {
        World::Blow blow;
        for (int i = 0; i < 20 && !blow.hit; ++i) {
            blow = w.world.strikeMonster(
                m, 1000, [](const mm6r::rules::Random&) { return 100; }, rules.combat, rules.characters);
        }
        REQUIRE(blow.killed);
    }
    for (int i = 0; i < 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    REQUIRE(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Dead);
    REQUIRE(w.world.monsterActs()[1].state == mm6r::game::MonsterState::Dead);
    std::vector<std::size_t> searched;
    bool nearSearched = false; // till then a search of the near one finds nothing
    const World::TriggerView east{
        .eye = {0.0f, 0.0f, 100.0f}, .forward = {1.0f, 0.0f, 0.0f}, .searchDead = [&](std::size_t m) {
            searched.push_back(m);
            return (m != 0 || nearSearched) && w.world.searchMonster(m, rules.combat).searched;
        }};
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    // The far one is seen over the near body.
    CHECK(w.world.actNearest(east, 512.0f, World::Nearest::Lying));
    CHECK(searched == std::vector<std::size_t>{0, 1}); // the near one tried first
    nearSearched = true;
    CHECK(w.world.actNearest(east, 512.0f, World::Nearest::Lying));
    CHECK_FALSE(w.world.actNearest(east, 512.0f, World::Nearest::Lying));
}

TEST_CASE("World sees a monster behind another for an area strike, walls alone hiding it (the user's "
          "choice)") {
    // One at 300 and another at 1000 behind it, east of the party.
    WanderingWorld w(
        {300, 0, 0}, 4, {}, [](mm6r::data::OdmMap& land) { land.spawns[1].position = {1000, 0, 0}; }, 2);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    const World::TriggerView east{.eye = {0.0f, 0.0f, 100.0f}, .forward = {1.0f, 0.0f, 0.0f}};
    CHECK(w.world.monstersSeen(east, 4096.0f) == std::vector<std::size_t>{0});
    CHECK(w.world.monstersSeen(east, 4096.0f, false, false, false, /*throughMonsters=*/true) ==
          std::vector<std::size_t>{0, 1});
}

TEST_CASE("World finds the nearest monster standing in the view for the attack key, as the exe") {
    const auto& rules = mm6Ruleset();
    CHECK(rules.combat.aimReach == doctest::Approx(5120.0f));
    CHECK(rules.combat.sightAspect == doctest::Approx(1.6f));
    CHECK(rules.combat.nextTieBonus == mm6r::rules::Statistic::Accuracy);
    // A peaceful one at 300 and another at 1000, east of the party.
    WanderingWorld w(
        {300, 0, 0}, 0, {}, [](mm6r::data::OdmMap& land) { land.spawns[1].position = {1000, 0, 0}; }, 2);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    const World::TriggerView east{.eye = {0.0f, 0.0f, 100.0f}, .forward = {1.0f, 0.0f, 0.0f}};
    const World::TriggerView west{.eye = {0.0f, 0.0f, 100.0f}, .forward = {-1.0f, 0.0f, 0.0f}};
    CHECK(w.world.nearestFoe(east, rules.combat.aimReach) == std::optional<std::size_t>(0)); // peaceful too
    CHECK_FALSE(
        w.world.nearestFoe(east, rules.combat.aimReach, true).has_value()); // a shot: the hostile alone
    WanderingWorld angry({300, 0, 0}, 4);
    angry.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    CHECK(angry.world.nearestFoe(east, rules.combat.aimReach, true) == std::optional<std::size_t>(0));
    CHECK_FALSE(w.world.nearestFoe(west, rules.combat.aimReach).has_value()); // behind
    CHECK_FALSE(w.world.nearestFoe(east, 200.0f).has_value());                // too deep
    // The near one dead: the far one, its body hiding nothing.
    killMonster(w);
    CHECK(w.world.nearestFoe(east, rules.combat.aimReach) == std::optional<std::size_t>(1));
}

TEST_CASE("World: what the party sees for its aim is as wide as the rules say, not as the screen") {
    const auto& rules = mm6Ruleset();
    // One 1000 ahead and 1000 to the side, 45 degrees off the middle: on a
    // 21:9 screen (1.2 to each side at a vertical tangent of 0.5), not in
    // the rules' 16:10 (0.8).
    WanderingWorld w({1000, 1000, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    constexpr float kUp = 0.5f;
    World::TriggerView view{.eye = {0.0f, 0.0f, 100.0f},
                            .forward = {1.0f, 0.0f, 0.0f},
                            .right = {0.0f, -1.0f, 0.0f},
                            .above = {0.0f, 0.0f, 1.0f},
                            .across = kUp * 2.4f,
                            .up = kUp,
                            .down = kUp};
    CHECK(w.world.nearestFoe(view, rules.combat.aimReach) == std::optional<std::size_t>(0));
    view.across = kUp * rules.combat.sightAspect;
    CHECK_FALSE(w.world.nearestFoe(view, rules.combat.aimReach).has_value());
}

TEST_CASE("World lets monsters walk through the dead, as the exe") {
    // A hostile one at 300 killed, another behind it at 600 coming at the party.
    WanderingWorld w(
        {300, 0, 0}, 4, {}, [](mm6r::data::OdmMap& land) { land.spawns[1].position = {600, 0, 0}; }, 2);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    killMonster(w);
    // The party beyond the body: the other must cross it to strike.
    w.world.placeParty({.position = {-400.0f, 0.0f, 0.0f}});
    for (int i = 0; i < 10 * 128 && w.world.monsters()[1].position[0] > 150; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(w.world.monsters()[1].position[0] <= 150); // past the body at 300
}

TEST_CASE("World lets a missile go no farther than 5120 from the party (the user's choice)") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({300, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    // An arrow straight north over the level land, 6000 a second: past 5120 in 0.86 s.
    w.world.shoot(
        std::nullopt, Vec3(0.0f, 1.0f, 0.0f), 1, 1000, [](const mm6r::rules::Random&, int) { return 1; },
        rules.combat, rules.characters, kMovement);
    for (int i = 0; i < 96; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    REQUIRE(w.world.missiles().size() == 1); // at 4500
    for (int i = 0; i < 32; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(w.world.missiles().empty());
}

TEST_CASE("World lets a trap's missile fly its whole life however far from the party, as the exe") {
    WanderingWorld w({300, 0, 0}, 0);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    // A fire bolt set off 8000 to the north, at the party.
    const World::ScriptCast cast{.spell = {.spell = 6, .level = 5, .mastery = 2},
                                 .from = Vec3(0.0f, 8000.0f, 100.0f),
                                 .to = Vec3(0.0f, 0.0f, 100.0f)};
    REQUIRE(w.world.castFrom(cast, 520, 1, 0.0f, 160.0f));
    for (int i = 0; i < 16; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(w.world.missiles().size() == 1);
}

TEST_CASE("World lets a trap's missile burst on a monster in its way, unhurt, as the exe") {
    // A monster 1000 to the east, the party at 0; a fire bolt set off 3000
    // east of the party, at it.
    WanderingWorld w({1000, 0, 0}, 0, [](mm6r::rules::MonsterActRules& acts) { acts.wanderRadius = {}; });
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    const auto before = w.world.monsters()[0].hitPoints;
    const World::ScriptCast cast{.spell = {.spell = 6, .level = 5, .mastery = 2},
                                 .from = Vec3(3000.0f, 0.0f, 100.0f),
                                 .to = Vec3(0.0f, 0.0f, 100.0f)};
    REQUIRE(w.world.castFrom(cast, 520, 1, 0.0f, 160.0f));
    bool burst = false;
    for (int i = 0; i < 512 && !burst; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        CHECK(w.world.takeScriptBlows().empty()); // it never reaches the party
        burst = w.world.missiles().empty() || w.world.missiles()[0].burst;
    }
    CHECK(burst);
    CHECK(w.world.monsters()[0].hitPoints == before);
}

TEST_CASE(
    "World lets a missile that meets something 5020 or farther from where it set out be gone, as the exe") {
    const auto& rules = mm6Ruleset();
    // An arrow at a monster 5100 off: it meets it some 5070 from the party.
    const auto blowsAt = [&rules](float lostBeyond) {
        WanderingWorld w({5100, 0, 0}, 0, [lostBeyond](mm6r::rules::MonsterActRules& acts) {
            acts.missiles.lostBeyond = lostBeyond;
            acts.wanderRadius = {}; // it stands where it is
        });
        w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
        w.world.shoot(
            0, Vec3(1.0f, 0.0f, 0.0f), 1, 1000, [](const mm6r::rules::Random&, int) { return 1; },
            rules.combat, rules.characters, kMovement);
        std::size_t blows = 0;
        for (int i = 0; i < 160; ++i) {
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
            blows += w.world.takeShotBlows().size();
        }
        CHECK(w.world.missiles().empty());
        return blows;
    };
    CHECK(blowsAt(0.0f) == 1); // no such bound: it strikes
    CHECK(blowsAt(5020.0f) == 0);
}

TEST_CASE("World lets a trap's missile strike however far it has flown (the original, the user's account)") {
    // A fire bolt set off 6000 east of the party, at it: it meets the party
    // some 5960 from where it set out, past the 5020 that ends any other;
    // the monster well off its way.
    WanderingWorld w({0, -3000, 0}, 0, [](mm6r::rules::MonsterActRules& acts) {
        acts.missiles.lostBeyond = 5020.0f;
        acts.wanderRadius = {};
    });
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    const World::ScriptCast cast{.spell = {.spell = 6, .level = 5, .mastery = 2},
                                 .from = Vec3(6000.0f, 300.0f, 100.0f),
                                 .to = Vec3(0.0f, 0.0f, 100.0f)};
    REQUIRE(w.world.castFrom(cast, 520, 1, 0.0f, 160.0f));
    bool burst = false;
    for (int i = 0; i < 4 * 128 && !burst && !w.world.missiles().empty(); ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        burst = !w.world.missiles().empty() && w.world.missiles()[0].burst;
    }
    REQUIRE(burst);
    CHECK(glm::length(mm6r::Vec2(w.world.missiles()[0].position)) < 200.0f); // on the party
}

TEST_CASE("World lets a missile of pictureReach meet the party as far out as its picture reaches") {
    // A fire bolt set off 3000 east of the party, at it: where it bursts, by
    // its radius, and with its kind's picture reaching 100 past that.
    const auto burstAt = [](bool pictured) {
        WanderingWorld w({0, -3000, 0}, 0, [pictured](mm6r::rules::MonsterActRules& acts) {
            acts.wanderRadius = {};
            if (pictured) {
                acts.missiles.pictureReach = {520};
            }
        });
        w.world.setPictureRadius([&w](std::uint16_t kind) {
            const auto* desc = w.maps.objectKinds.byId(kind);
            return desc != nullptr ? static_cast<float>(desc->radius) + 100.0f : 0.0f;
        });
        w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
        const World::ScriptCast cast{.spell = {.spell = 6, .level = 5, .mastery = 2},
                                     .from = Vec3(3000.0f, 0.0f, 100.0f),
                                     .to = Vec3(0.0f, 0.0f, 100.0f)};
        REQUIRE(w.world.castFrom(cast, 520, 1, 0.0f, 160.0f));
        for (int i = 0; i < 4 * 128 && !w.world.missiles().empty(); ++i) {
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
            if (!w.world.missiles().empty() && w.world.missiles()[0].burst) {
                return w.world.missiles()[0].position.x;
            }
        }
        FAIL("no burst");
        return 0.0f;
    };
    const float byRadius = burstAt(false);
    const float byPicture = burstAt(true);
    CHECK(byPicture - byRadius == doctest::Approx(100.0f).epsilon(0.15));
}

TEST_CASE("World makes a splash of an arrow fallen into the sea, as the exe") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({300, 0, 0}, 0);
    w.maps.waterMaps = {"oute3"};
    REQUIRE(w.world.enter("oute3.odm", {}).ok());
    mm6r::rules::ObjectRules objects;
    objects.splash = 800;
    objects.splashAbove = 60.0f;
    w.world.setObjectRules(objects);
    w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    // Shot steeply down ahead, it is in the water at once.
    w.world.shoot(
        std::nullopt, glm::normalize(Vec3(0.0f, 1.0f, -1.0f)), 1, 1000,
        [](const mm6r::rules::Random&, int) { return 1; }, rules.combat, rules.characters, kMovement);
    for (int i = 0; i < 16; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    REQUIRE(w.world.missiles().size() == 1);
    const auto& splash = w.world.missiles()[0];
    CHECK(splash.kind == 800);
    CHECK(splash.burst);
    CHECK(splash.position.z == doctest::Approx(60.0f));
    // It stands its lifetime, 48 ticks, and is gone.
    for (int i = 0; i < 48; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(w.world.missiles().empty());
}

TEST_CASE("World's alarm: red by a hostile one within its blow, yellow within 5120, as the exe") {
    const auto& rules = mm6Ruleset();
    CHECK(rules.combat.alarmNear == doctest::Approx(5120.0f));
    CHECK(rules.combat.alarmClose == doctest::Approx(307.2f));
    WanderingWorld peaceful({300, 0, 0}, 0);
    peaceful.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    CHECK(peaceful.world.alarm(rules.combat) == World::Alarm::Safe);
    WanderingWorld close({300, 0, 0}, 4); // 300 less its radius 30
    close.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    CHECK(close.world.alarm(rules.combat) == World::Alarm::Close);
    WanderingWorld near({3000, 0, 0}, 4);
    near.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    CHECK(near.world.alarm(rules.combat) == World::Alarm::Near);
    // Within the party's blow (407.2) but past the monster's (307.2): red
    // by the user's choice, yellow as the exe.
    WanderingWorld struck({400, 0, 0}, 4);
    struck.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    CHECK(rules.combat.alarmAtReach);
    CHECK(struck.world.alarm(rules.combat) == World::Alarm::Close);
    auto exe = rules.combat;
    exe.alarmAtReach = false;
    CHECK(struck.world.alarm(exe) == World::Alarm::Near);
    WanderingWorld far({8000, 0, 0}, 4);
    far.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    CHECK(far.world.alarm(rules.combat) == World::Alarm::Safe);
}

TEST_CASE("World gives a charged wand of a dead monster's treasure") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({300, 0, 0}, 4, {}, {}, 1, "0", "L1Wand");
    w.maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "135\ta\tWand\t50\tWeaponW\tMisc\tS2\t30\r\n",
                                    "ITEMS.TXT")
            .value());
    w.maps.bonusTables.random.items = {{.number = 135, .chance = {10, 0, 0, 0, 0, 0}}};
    w.world.setItemKinds({{42, {.equip = {"WeaponW"}, .skills = {}}}});
    killMonster(w);
    REQUIRE(w.world.searchMonster(0, rules.combat).item.has_value());
    const auto bag = w.world.bag();
    const auto wand = std::ranges::find(bag, 135, &mm6r::rules::CharacterItem::number);
    REQUIRE(wand != bag.end());
    CHECK(wand->charges >= 30);
    CHECK(wand->charges <= 35);
}

TEST_CASE("World gives the item a dead monster carries when searched") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({300, 0, 0}, 4, {}, {}, 1, "0", "0", 77);
    killMonster(w);
    const auto loot = w.world.searchMonster(0, rules.combat);
    CHECK(loot.searched);
    CHECK(loot.gold == 0);
    CHECK(loot.item.has_value());
    CHECK(std::ranges::any_of(w.world.bag(), [](const auto& item) { return item.number == 77; }));
    CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Removed);
}

TEST_CASE("World gives what a monster of the map carries when searched, after its kind's quest item") {
    FakeMaps maps;
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("481\theart\tSpider Queen's Heart\t0\t\t\t\t\t\t\tHeart\t12\r\n"
                                    "506\tscroll5\tDevil Plans\t0\t\t\t\t\t\t\tScroll\t12\r\n",
                                    "ITEMS.TXT")
            .value());
    mm6r::data::DlvMonster queen;
    queen.kind = 1;
    queen.position = {100, 0, 0};
    queen.hitPoints = 0; // dead
    queen.carried = 481;
    maps.indoorMap.state.monsters = {queen, queen};
    maps.indoorMap.state.monsters[1].carried = 506;
    const auto table =
        mm6r::data::TabTable::parse("1\tSpiderA\tQueen Spider\t1\t10\t0\t5\t0\t0\tN\r\n", "MONSTERS.TXT");
    REQUIRE(table.ok());
    const auto kinds = mm6r::data::MonsterTable::parse(table.value());
    const auto list =
        mm6r::data::MonsterList::parse(mm6r::test::monsterList({{.name = "SpiderA", .standing = ""}}));
    REQUIRE(list.ok());
    World world(maps, kTravel);
    world.setMonsterSpawn({.rules = {}, .mapOf = {}, .kinds = &kinds, .list = &list.value(), .sectorOf = {}});
    auto objects = mm6r::rules::ObjectRules{};
    objects.foundQuestBits = {{506, 184}};
    world.setObjectRules(objects);
    REQUIRE(world.enter("d01.blv", {}).ok());
    world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
    const auto& rules = mm6Ruleset();
    const auto loot = world.searchMonster(0, rules.combat);
    CHECK(loot.searched);
    CHECK(loot.item == std::optional<std::string>("Spider Queen's Heart"));
    CHECK(std::ranges::any_of(world.bag(), [](const auto& item) { return item.number == 481; }));
    CHECK(world.monsters()[0].carried == 0);
    CHECK(world.monsterActs()[0].state == mm6r::game::MonsterState::Removed);
    // Devil Plans found: its quest bit for the seer.
    CHECK_FALSE(world.questBits().contains(184));
    REQUIRE(world.searchMonster(1, rules.combat).searched);
    CHECK(world.questBits().contains(184));
}

TEST_CASE("World keeps the monsters killed dead and the bodies searched gone when the party comes back") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({300, 0, 0}, 4, {}, {}, 2, "0", "3D1");
    killMonster(w);
    REQUIRE(w.world.searchMonster(0, rules.combat).searched);
    REQUIRE(strikeUntilHit(w, 100).killed == false); // the first is gone: the blow is at nothing
    REQUIRE(w.world.enter("oute3.odm", {}).ok());
    REQUIRE(w.world.monsters().size() == 2);
    CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Removed);
    CHECK(w.world.goneMonsters().contains(0));
    CHECK(w.world.monsters()[0].hitPoints == 0);
    CHECK(w.world.monsterActs()[1].state != mm6r::game::MonsterState::Dead);
    CHECK(w.world.monsters()[1].hitPoints == 10);
}

TEST_CASE("World takes the time off the characters' recovery") {
    WanderingWorld w({10000, 0, 0}, 0);
    w.world.roster().characters[0].recovery = 128;
    w.world.roster().characters[1].recovery = 10;
    for (int i = 0; i < 64; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(w.world.roster().characters[0].recovery == 64);
    CHECK(w.world.roster().characters[1].recovery == 0);
}

TEST_CASE(
    "World takes the time off half as fast again for one wearing an item of Recovery, at any frame rate") {
    WanderingWorld w({10000, 0, 0}, 0);
    mm6r::rules::HarmRules harm;
    harm.recoverySpecials = {17};
    harm.recoveryPercent = 50;
    w.world.setHarmRules(harm);
    auto& quick = w.world.roster().characters[2];
    quick.items.push_back({.number = 1, .special = 17});
    quick.equipment.at(static_cast<std::size_t>(mm6r::rules::EquipmentSlot::Ring1)) =
        static_cast<std::int32_t>(quick.items.size());
    quick.recovery = 128;
    w.world.roster().characters[0].recovery = 128;
    for (int i = 0; i < 64; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(w.world.roster().characters[0].recovery == 64);
    CHECK(quick.recovery == 128 - 96);
}

TEST_CASE("World turns a monster of hostility 1 hostile when the party comes close") {
    WanderingWorld w({1000, 0, 0}, 1);
    REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK(w.world.monsters()[0].hostility == 1);
    w.world.placeParty({.position = {800.0f, 0.0f, 0.0f}});
    REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK(w.world.monsters()[0].hostility == 4);
}

TEST_CASE("World lets monsters that stand in each other walk apart, so both come at the party") {
    WanderingWorld w({3000, 0, 0}, 4, {}, {}, 2);
    REQUIRE(placeOf(w.world.monsters()[0]) == placeOf(w.world.monsters()[1]));
    for (int i = 0; i < 30 * 128; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    for (const auto& monster : w.world.monsters()) {
        CHECK(glm::length(placeOf(monster)) < 1000.0f);
    }
}

namespace {

// The turn-based mode of rules/mm6.json on `w`, every character joining
// with a recovery of 100; the clock running.
void turnsOn(WanderingWorld& w) {
    std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string json((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const auto rules = mm6r::rules::parseTurnRules(json, "mm6.json");
    REQUIRE(rules.ok());
    w.world.setTurnRules(rules.value(),
                         [](const mm6r::rules::Character&) { return std::optional<int>(100); });
    w.world.clock() = mm6r::game::GameClock({.gameSecondsPerRealSecond = 30.0f});
    REQUIRE(w.world.beginTurns());
}

// Steps `w` a tick at a time until `done`; false if it never is in a minute.
bool stepUntil(WanderingWorld& w, const std::function<bool()>& done,
               const mm6r::game::MotionInput& input = {}) {
    for (int i = 0; i < 60 * 128; ++i) {
        if (done()) {
            return true;
        }
        REQUIRE(w.world.step(input, kMovement, 1.0f / 128.0f).ok());
    }
    return done();
}

// A turn of 100 units of the queue, as the recovery in ticks it is.
constexpr int kTurn = 213;

// As stepUntil, each character taking its turn as it comes, at kTurn.
bool stepTakingTurns(WanderingWorld& w, const std::function<bool()>& done) {
    return stepUntil(w, [&] {
        if (w.world.turnOf()) {
            w.world.tookTurn(kTurn);
        }
        return done();
    });
}

// The turns of a round's party phase, each at `cost(character)` ticks, then
// on to the next round's.
std::vector<std::size_t> takeRound(WanderingWorld& w, const std::function<int(std::size_t)>& cost) {
    std::vector<std::size_t> taken;
    while (const auto who = w.world.turnOf()) {
        taken.push_back(*who);
        w.world.tookTurn(cost(*who));
    }
    REQUIRE(stepUntil(w, [&] { return w.world.turnOf().has_value(); }));
    return taken;
}

} // namespace

TEST_CASE("World's turn-based mode: the party's phase first, the clock standing, the party not walking") {
    WanderingWorld w({3000, 0, 0}, 4);
    turnsOn(w);
    CHECK(w.world.turnBased());
    CHECK_FALSE(w.world.beginTurns());
    CHECK_FALSE(w.world.monstersActing());
    REQUIRE(w.world.partyTurns() != nullptr);
    CHECK(w.world.partyTurns()->entries().size() == 4);
    // The quickest first, selected; all ready, each to act in the first
    // round (deviations W19).
    const auto who = w.world.turnOf();
    REQUIRE(who);
    CHECK(w.world.selected() == *who);
    for (const auto& character : w.world.roster().characters) {
        CHECK(character.recovery == 0);
    }
    // The party does not walk, the clock stands, the monster waits.
    const auto clock = w.world.clock().ticks();
    const Vec3 party = w.world.party().position;
    const Vec3 start = placeOf(w.world.monsters()[0]);
    for (int i = 0; i < 128; ++i) {
        REQUIRE(w.world.step({.forward = 1.0f, .strafe = 1.0f, .jump = true}, kMovement, 1.0f / 128.0f).ok());
    }
    CHECK(w.world.party().position.x == doctest::Approx(party.x));
    CHECK(w.world.party().position.y == doctest::Approx(party.y));
    CHECK(w.world.clock().ticks() == clock);
    CHECK(glm::length(placeOf(w.world.monsters()[0]) - start) < 1.0f);
    CHECK(w.world.turnOf() == who);
    // Leaving, what each waits becomes its recovery.
    CHECK(w.world.endTurns());
    CHECK_FALSE(w.world.turnBased());
    CHECK_FALSE(w.world.endTurns());
}

TEST_CASE("World's turn-based mode: the turns taken, a round is over, the clock moves on by 426 ticks") {
    WanderingWorld w({8000, 0, 0}, 0);
    turnsOn(w);
    const auto clock = w.world.clock().ticks();
    int turns = 0;
    while (const auto who = w.world.turnOf()) {
        w.world.tookTurn(kTurn);
        // It waits, its gem white.
        CHECK(w.world.roster().characters[*who].recovery > 0);
        ++turns;
    }
    // Each at 2 to 5, a turn of 100: one each in the round.
    CHECK(turns == 4);
    REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK(w.world.monstersActing());
    CHECK_FALSE(w.world.endTurns());
    REQUIRE(stepUntil(w, [&] { return w.world.turnOf().has_value(); }));
    CHECK(w.world.clock().ticks() == clock + 426);
    CHECK(w.world.partyTurns()->rounds() == 2);
}

TEST_CASE("World's turn-based mode ends as the party comes back from death, in either phase and on any map") {
    const Placement at{.position = {512.0f, -512.0f, 0.0f}, .yaw = 1.0f};
    for (const std::string map : {"oute3.odm", "outd3.odm"}) {
        for (const bool monstersPhase : {false, true}) {
            CAPTURE(map);
            CAPTURE(monstersPhase);
            WanderingWorld w({8000, 0, 0}, 0);
            turnsOn(w);
            while (monstersPhase && w.world.turnOf()) {
                w.world.tookTurn(kTurn);
            }
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
            REQUIRE(w.world.monstersActing() == monstersPhase);
            const auto clock = w.world.clock().ticks();
            REQUIRE(w.world.returnFromDeath(map, 2, at).ok());
            CHECK_FALSE(w.world.turnBased());
            CHECK(w.world.mapFile() == map);
            CHECK(w.world.party().position.x == at.position.x);
            CHECK(w.world.party().position.y == at.position.y);
            CHECK(w.world.clock().ticks() > clock);
            // What each still waited after its turn is its recovery.
            for (const auto& character : w.world.roster().characters) {
                CHECK((character.recovery > 0 || !monstersPhase));
            }
            for (int i = 0; i < 128; ++i) {
                REQUIRE(w.world.step({.forward = 1.0f}, kMovement, 1.0f / 128.0f).ok());
            }
            CHECK(glm::length(w.world.party().position - at.position) > 1.0f);
        }
    }
}

TEST_CASE("World's turn-based mode: the monsters' phase plays faster than real time, as the rules say") {
    WanderingWorld w({8000, 0, 0}, 0);
    turnsOn(w);
    while (w.world.turnOf()) {
        w.world.tookTurn(kTurn);
    }
    REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    REQUIRE(w.world.monstersActing());
    int steps = 1;
    while (w.world.monstersActing() && steps < 1000) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        ++steps;
    }
    // A round of 213 ticks at twice the pace: some 107 ticks of real time.
    CHECK(steps >= 105);
    CHECK(steps <= 112);
}

TEST_CASE("World's turn-based mode: each acts as often as its recovery lets it, a long one passes a round") {
    WanderingWorld w({8000, 0, 0}, 0);
    turnsOn(w);
    // The first quick, at 50 units; the others a spell of 220.
    const auto first = *w.world.turnOf();
    const auto cost = [first](std::size_t who) { return who == first ? 107 : 470; };
    const auto round1 = takeRound(w, cost);
    CHECK(round1.size() == 5);
    CHECK(std::ranges::count(round1, first) == 2);
    // The others' 220 run on past the second round's end.
    CHECK(takeRound(w, cost) == std::vector<std::size_t>{first, first});
    CHECK(takeRound(w, cost).size() == 5);
}

TEST_CASE(
    "World's turn-based mode: a hostile monster at hand strikes in its phase as often as in real time") {
    constexpr int kRounds = 3;
    WanderingWorld w({200, 0, 0}, 4);
    w.world.setMonsterBlows(mm6Ruleset().monsterBlows);
    turnsOn(w);
    std::size_t blows = 0;
    bool acting = false;
    REQUIRE(stepTakingTurns(w, [&] {
        const auto struck = w.world.takeMonsterBlows();
        // None in the party's phase (a step begun in it and still in it).
        if (!acting && !w.world.monstersActing()) {
            CHECK(struck.empty());
        }
        acting = w.world.monstersActing();
        blows += struck.size();
        return w.world.partyTurns()->rounds() > kRounds;
    }));
    // In real time, as long as its phases.
    WanderingWorld live({200, 0, 0}, 4);
    live.world.setMonsterBlows(mm6Ruleset().monsterBlows);
    std::size_t liveBlows = 0;
    for (int i = 0; i < kRounds * kTurn; ++i) {
        REQUIRE(live.world.step({}, kMovement, 1.0f / 128.0f).ok());
        liveBlows += live.world.takeMonsterBlows().size();
    }
    CHECK_GE(blows, kRounds); // Rec 100: a blow a round
    CHECK_GE(blows + 1, liveBlows);
    CHECK_LE(blows, liveBlows + 1);
}

TEST_CASE(
    "World's turn-based mode: a monster far off comes in its phase as far as in real time, straight on") {
    WanderingWorld w({3000, 0, 0}, 4);
    turnsOn(w);
    REQUIRE(stepTakingTurns(w, [&] { return w.world.monstersActing(); }));
    const Vec3 start = placeOf(w.world.monsters()[0]);
    float went = 0.0f;
    Vec3 at = start;
    REQUIRE(stepUntil(w, [&] {
        went += glm::length(placeOf(w.world.monsters()[0]) - at);
        at = placeOf(w.world.monsters()[0]);
        return !w.world.monstersActing();
    }));
    // Straight on: its way is as long as how far it came.
    CHECK(glm::length(at - start) > went * 0.95f);
    // In real time, once it goes at the party, zigzagging: as long a way.
    WanderingWorld live({3000, 0, 0}, 4);
    REQUIRE(live.untilWalking());
    float liveWent = 0.0f;
    for (int i = 0; i < kTurn; ++i) {
        const Vec3 from = placeOf(live.world.monsters()[0]);
        REQUIRE(live.world.step({}, kMovement, 1.0f / 128.0f).ok());
        liveWent += glm::length(placeOf(live.world.monsters()[0]) - from);
    }
    CHECK(liveWent > 300.0f);
    CHECK(went > liveWent * 0.8f);
    CHECK(went < liveWent * 1.2f);
}

TEST_CASE(
    "World's turn-based mode: the characters shoot one after another, the monsters wait for the arrows") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({200, 0, 0}, 4);
    w.world.setMonsterBlows(rules.monsterBlows);
    turnsOn(w);
    const auto state = [&w] { return w.world.monsterActs()[0].state; };
    int shots = 0;
    int whileFlying = 0;
    REQUIRE(stepUntil(w, [&] {
        if (w.world.turnOf()) {
            // Each character shoots north, away from the monster, at once
            // on its turn, arrows of the others still in the air.
            whileFlying += w.world.partyMissilesFlying() ? 1 : 0;
            w.world.shoot(
                std::nullopt, Vec3(0.0f, 1.0f, 0.0f), 1, 1000,
                [](const mm6r::rules::Random&, int) { return 1; }, rules.combat, rules.characters, kMovement);
            w.world.tookTurn(kTurn);
            ++shots;
        }
        if (state() == mm6r::game::MonsterState::MeleeAttack) {
            CHECK_FALSE(w.world.partyMissilesFlying());
            return true;
        }
        return false;
    }));
    CHECK(shots >= 2);
    CHECK(whileFlying >= 1);
}

TEST_CASE(
    "World's turn-based mode: a shot's dice are thrown as it leaves, the slain falling as it reaches them") {
    const auto& rules = mm6Ruleset();
    WanderingWorld w({1500, 0, 0}, 4, {}, {}, 2);
    turnsOn(w);
    REQUIRE(w.world.monsters().size() == 2);
    REQUIRE(w.world.turnOf());
    const auto state = [&w](std::size_t m) { return w.world.monsterActs()[m].state; };
    const Vec3 way = placeOf(w.world.monsters()[0]) - w.world.party().position;
    // A master's two arrows at the first, each slaying.
    w.world.shoot(
        0, way, 2, 1000, [](const mm6r::rules::Random&, int) { return 1000; }, rules.combat, rules.characters,
        kMovement);
    w.world.tookTurn(kTurn);
    REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    // Slain as they left, the second flying on past the first slain to the
    // one beside it; standing till the arrows reach them, fallen for the next.
    CHECK(w.world.doomed(0));
    CHECK(w.world.doomed(1));
    CHECK(state(0) != mm6r::game::MonsterState::Dying);
    CHECK(w.world.monsters()[0].hitPoints <= 0);
    CHECK_FALSE(w.world.missiles().empty());
    CHECK(w.world.partyMissilesFlying());
    CHECK(w.world.takeShotBlows().empty());
    int steps = 0;
    REQUIRE(stepUntil(w, [&] {
        ++steps;
        return state(0) == mm6r::game::MonsterState::Dying;
    }));
    CHECK(steps > 10);
    CHECK_FALSE(w.world.doomed(0));
    CHECK_FALSE(w.world.takeShotBlows().empty());
    REQUIRE(stepUntil(w, [&] { return !w.world.partyMissilesFlying(); }));
    CHECK(state(1) == mm6r::game::MonsterState::Dying);
    CHECK_FALSE(w.world.doomed(1));
}

TEST_CASE("World's turn-based mode: a monster that shoots shoots in its phase from afar") {
    WanderingWorld w({3000, 0, 0}, 4, {}, {}, 1, "Fire");
    turnsOn(w);
    REQUIRE(stepTakingTurns(w, [&] {
        return std::ranges::any_of(w.world.missiles(), [](const auto& m) { return m.kind == 520; });
    }));
    CHECK(glm::length(placeOf(w.world.monsters()[0])) > 2000.0f);
}

TEST_CASE(
    "World: in Goblinwatch a monster knows of the party only within sight or in its sector, as the exe" *
    doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& rules = mm6Ruleset();
    World world(maps.value(), rules.travel);
    const auto sectorOf = [&world](Vec3 point) -> std::optional<std::size_t> {
        const auto* map = world.indoor();
        return map != nullptr ? mm6r::render::findSector(map->geometry, point) : std::nullopt;
    };
    world.setMonsterSpawn(
        {.rules = rules.spawn,
         .mapOf = [&](std::string_view file) { return catalog.value().mapStats().find(file); },
         .kinds = &catalog.value().monsterKinds(),
         .list = &catalog.value().monsters(),
         .sectorOf = sectorOf});
    world.setMonsterActs(rules.monsterActs, [](std::uint16_t, mm6r::data::MonsterPose) { return 64; });
    REQUIRE(world.enterAtStart("d01.blv").ok());
    REQUIRE(world.step({}, rules.movement, 1.0f / 64.0f).ok());
    const Vec3 party = world.party().position;
    const auto partySector = sectorOf(party);
    const auto monsters = world.monsters();
    const auto acts = world.monsterActs();
    REQUIRE(monsters.size() > 100);
    std::size_t woken = 0;
    for (std::size_t i = 0; i < monsters.size(); ++i) {
        if (!acts[i].woken) {
            continue;
        }
        ++woken;
        const bool inSector = partySector && monsters[i].sector > 0 &&
                              static_cast<std::size_t>(monsters[i].sector) == *partySector;
        CHECK((inSector || glm::length(placeOf(monsters[i]) - party) <= rules.monsterActs.sightIndoors));
    }
    CHECK(woken < monsters.size() / 4);
}

TEST_CASE("World: a monster a map names plays by the numbers of its record, its experience its kind's" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& rules = mm6Ruleset();
    World world(maps.value(), rules.travel);
    world.setMonsterSpawn({.rules = rules.spawn,
                           .mapOf = {},
                           .kinds = &catalog.value().monsterKinds(),
                           .list = &catalog.value().monsters(),
                           .sectorOf = {},
                           .records = rules.monsterRecord});
    world.setMonsterActs(rules.monsterActs, [](std::uint16_t, mm6r::data::MonsterPose) { return 64; });
    // The first monster a map names, beside its kind in MONSTERS.TXT.
    const auto first = [&](const char* map) {
        REQUIRE(world.enterAtStart(map).ok());
        REQUIRE(!world.monsters().empty());
        const auto* own = world.monsterKind(0);
        const auto* kind = catalog.value().monsterKinds().byNumber(world.monsters()[0].kind);
        REQUIRE(own != nullptr);
        REQUIRE(kind != nullptr);
        CHECK(own->experience == kind->experience);
        CHECK(own->speed == kind->speed);
        CHECK(own->recovery == kind->recovery);
        CHECK(own->hitPoints == world.monsters()[0].hitPoints);
        return std::pair(*own, *kind);
    };
    // A dwarf lord weaker than the others.
    const auto [dwarf, lord] = first("d05.blv");
    CHECK(dwarf.level < lord.level);
    CHECK(dwarf.hitPoints < lord.hitPoints);
    // A peasant of a hundred levels who mostly casts.
    const auto [caster, peasant] = first("t8.blv");
    CHECK(caster.level == 100);
    CHECK(peasant.level < 10);
    CHECK(!caster.spell.empty());
    CHECK(caster.spellPercent > 50);
    CHECK(peasant.spell.empty());
    // The Reactor, whose record holds its kind's own numbers: read as the table.
    const auto [reactor, row] = first("hive.blv");
    CHECK(reactor.level == row.level);
    CHECK(reactor.hitPoints == row.hitPoints);
    CHECK(reactor.armorClass == row.armorClass);
    CHECK(reactor.flies == row.flies);
    CHECK(reactor.resistances == row.resistances);
    CHECK(reactor.attack.type == row.attack.type);
    CHECK(rules.monsterActs.missiles.first.contains(reactor.attack.missile));
    CHECK(reactor.attack.damage.count == row.attack.damage.count);
    CHECK(reactor.attack.damage.sides == row.attack.damage.sides);
    CHECK(reactor.attack.damage.bonus == row.attack.damage.bonus);
    CHECK(reactor.treasure.chance == row.treasure.chance);
    CHECK(reactor.treasure.gold.count == row.treasure.gold.count);
    CHECK(reactor.treasure.itemLevel == row.treasure.itemLevel);
}

TEST_CASE("World: it snows in the Frozen Highlands until winter is ended there" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), mm6Ruleset().travel);
    REQUIRE(world.enterAtStart("outc1.odm").ok());
    CHECK(world.snows());
    world.setQuestBits({228}); // the Hermit's word
    CHECK(world.snows());      // as the party comes next
    REQUIRE(world.enterAtStart("outc1.odm").ok());
    CHECK_FALSE(world.snows());
}

TEST_CASE("World: in Goblinwatch the monsters going at the party pass through none of its faces" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& rules = mm6Ruleset();
    World world(maps.value(), rules.travel);
    world.setMonsterSpawn(
        {.rules = rules.spawn,
         .mapOf = [&](std::string_view file) { return catalog.value().mapStats().find(file); },
         .kinds = &catalog.value().monsterKinds(),
         .list = &catalog.value().monsters(),
         .sectorOf = [&world](Vec3 point) -> std::optional<std::size_t> {
             const auto* map = world.indoor();
             return map != nullptr ? mm6r::render::findSector(map->geometry, point) : std::nullopt;
         }});
    world.setMonsterActs(rules.monsterActs, [](std::uint16_t, mm6r::data::MonsterPose) { return 64; });
    REQUIRE(world.enterAtStart("d01.blv").ok());
    std::vector<Vec3> was;
    for (const auto& monster : world.monsters()) {
        was.push_back(placeOf(monster));
    }
    // The party stands among one group after another (the sloping walls of
    // the caves, their stairs and low ceilings), and every step of every
    // monster is a clear line at its middle.
    constexpr int kSteps = 60 * 60;
    constexpr int kStay = 60 * 6;
    std::size_t through = 0;
    for (int step = 0; step < kSteps; ++step) {
        if (step % kStay == 0) {
            const auto monsters = world.monsters();
            auto placement = world.party();
            placement.position =
                placeOf(monsters[(static_cast<std::size_t>(step / kStay) * 17) % monsters.size()]);
            world.placeParty(placement);
        }
        REQUIRE(world.step({}, rules.movement, 1.0f / 60.0f).ok());
        const auto monsters = world.monsters();
        for (std::size_t i = 0; i < monsters.size(); ++i) {
            const Vec3 now = placeOf(monsters[i]);
            const Vec3 middle(0.0f, 0.0f, static_cast<float>(monsters[i].height) / 2.0f);
            if (now != was[i] && !world.collider().clear(was[i] + middle, now + middle)) {
                ++through;
            }
            was[i] = now;
        }
    }
    CHECK(through == 0);
}

TEST_CASE("World: in Snergle's Iron Mines monsters going at the party are held nowhere long, the big ones "
          "giving through the doorways, and through no face" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& rules = mm6Ruleset();
    World world(maps.value(), rules.travel);
    world.setMonsterSpawn(
        {.rules = rules.spawn,
         .mapOf = [&](std::string_view file) { return catalog.value().mapStats().find(file); },
         .kinds = &catalog.value().monsterKinds(),
         .list = &catalog.value().monsters(),
         .sectorOf = [&world](Vec3 point) -> std::optional<std::size_t> {
             const auto* map = world.indoor();
             return map != nullptr ? mm6r::render::findSector(map->geometry, point) : std::nullopt;
         }});
    world.setMonsterActs(rules.monsterActs, [](std::uint16_t, mm6r::data::MonsterPose) { return 64; });
    REQUIRE(world.enterAtStart("d09.blv").ok());
    // The party at one monster's place after another; each second, how long
    // each monster going at it, not near it, has stood (before the rubber
    // the biggest stood at the doorways for five seconds and more).
    constexpr int kSteps = 60 * 120;
    constexpr int kStay = 60 * 12;
    constexpr float kNear = 400.0f;
    constexpr float kStill = 8.0f;
    constexpr std::uint16_t kBig = 100;
    std::vector<Vec3> second;
    std::vector<int> held(world.monsters().size(), 0);
    int longest = 0;
    int longestBig = 0;
    std::size_t through = 0;
    std::vector<Vec3> was;
    for (const auto& monster : world.monsters()) {
        was.push_back(placeOf(monster));
    }
    for (int step = 0; step < kSteps; ++step) {
        const auto monsters = world.monsters();
        if (step % kStay == 0) {
            auto placement = world.party();
            placement.position =
                placeOf(monsters[(static_cast<std::size_t>(step / kStay) * 7) % monsters.size()]);
            world.placeParty(placement);
        }
        if (step % 60 == 0) {
            for (std::size_t i = 0; i < second.size(); ++i) {
                const float away = glm::length(placeOf(monsters[i]) - world.party().position) -
                                   static_cast<float>(monsters[i].radius);
                const bool still = world.monsterActs()[i].state == mm6r::game::MonsterState::Pursuing &&
                                   away > kNear && glm::length(placeOf(monsters[i]) - second[i]) < kStill;
                held[i] = still ? held[i] + 1 : 0;
                longest = std::max(longest, held[i]);
                if (monsters[i].radius >= kBig) {
                    longestBig = std::max(longestBig, held[i]);
                }
            }
            second.clear();
            for (const auto& monster : monsters) {
                second.push_back(placeOf(monster));
            }
        }
        REQUIRE(world.step({}, rules.movement, 1.0f / 60.0f).ok());
        const auto now = world.monsters();
        for (std::size_t i = 0; i < now.size(); ++i) {
            const Vec3 at = placeOf(now[i]);
            const Vec3 middle(0.0f, 0.0f, static_cast<float>(now[i].height) / 2.0f);
            if (at != was[i] && !world.collider().clear(was[i] + middle, at + middle)) {
                ++through;
            }
            was[i] = at;
        }
    }
    CHECK(longestBig <= 1);
    CHECK(longest <= 3);
    CHECK(through == 0);
}

TEST_CASE(
    "World: in Goblinwatch monsters that do not see the party come round to it, and go home when it is far" *
    doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& rules = mm6Ruleset();
    struct Seen {
        std::size_t blind = 0;
        std::size_t came = 0;
        std::size_t away = 0;
        std::size_t home = 0;
        double slowest = 0.0;
        double all = 0.0;
    };
    // The party among the monsters below the mound till they go at it, then
    // at the place of the monster numbered `spot`, out of their sight but
    // within their reach, then far away.
    const auto play = [&](std::size_t spot, bool ways) {
        World world(maps.value(), rules.travel);
        world.setMonsterSpawn(
            {.rules = rules.spawn,
             .mapOf = [&](std::string_view file) { return catalog.value().mapStats().find(file); },
             .kinds = &catalog.value().monsterKinds(),
             .list = &catalog.value().monsters(),
             .sectorOf = [&world](Vec3 point) -> std::optional<std::size_t> {
                 const auto* map = world.indoor();
                 return map != nullptr ? mm6r::render::findSector(map->geometry, point) : std::nullopt;
             }});
        auto acts = rules.monsterActs;
        if (!ways) {
            acts.ways.reset();
        }
        world.setMonsterActs(acts, [](std::uint16_t, mm6r::data::MonsterPose) { return 64; });
        REQUIRE(world.enterAtStart("d01.blv").ok());
        Seen seen;
        const auto stay = [&](Vec3 at, int steps) {
            auto placement = world.party();
            placement.position = at;
            for (int step = 0; step < steps; ++step) {
                world.placeParty(placement);
                const auto before = std::chrono::steady_clock::now();
                REQUIRE(world.step({}, rules.movement, 1.0f / 60.0f).ok());
                const std::chrono::duration<double, std::milli> took =
                    std::chrono::steady_clock::now() - before;
                seen.slowest = std::max(seen.slowest, took.count());
                seen.all += took.count();
            }
        };
        const Vec3 among(6800.0f, 5100.0f, 128.0f);
        const Vec3 lift(0.0f, 0.0f, 50.0f);
        const Vec3 hidden = placeOf(world.monsters()[spot]);
        const float apart = glm::length(hidden - among);
        constexpr float kLeast = 1200.0f;
        constexpr float kMost = 4000.0f;
        if (apart < kLeast || apart > kMost || world.collider().clear(hidden + lift, among + lift)) {
            return seen;
        }
        stay(among, 60);
        std::vector<std::size_t> blind;
        for (std::size_t i = 0; i < world.monsters().size(); ++i) {
            const Vec3 at = placeOf(world.monsters()[i]);
            if (world.monsterActs()[i].woken && world.monsters()[i].hostility == 4 &&
                glm::length(at - hidden) < 4500.0f && !world.collider().clear(at + lift, hidden + lift)) {
                blind.push_back(i);
            }
        }
        seen.blind = blind.size();
        stay(hidden, 60 * 30);
        const auto start = [&world](std::size_t i) {
            const auto& from = world.monsters()[i].startPosition;
            return Vec3(from[0], from[1], from[2]);
        };
        std::vector<std::size_t> strayed;
        for (const auto i : blind) {
            const Vec3 at = placeOf(world.monsters()[i]);
            seen.came += world.collider().clear(at + lift, hidden + lift) ? 1 : 0;
            if (glm::length(at - start(i)) > 1100.0f) {
                strayed.push_back(i);
            }
        }
        seen.away = strayed.size();
        stay({20000.0f, 20000.0f, 0.0f}, 60 * 90);
        for (const auto i : strayed) {
            seen.home += glm::length(placeOf(world.monsters()[i]) - start(i)) < 1100.0f ? 1 : 0;
        }
        return seen;
    };
    // A place on the floor below, a winding way and a narrow shaft away.
    constexpr std::size_t kSpot = 30;
    const auto exe = play(kSpot, false);
    const auto ours = play(kSpot, true);
    MESSAGE("came ", ours.came, " of ", ours.blind, " (the exe's ", exe.came, " of ", exe.blind, "); home ",
            ours.home, " of ", ours.away, " (the exe's ", exe.home, " of ", exe.away,
            "); the slowest step, ms: ", ours.slowest, " (", exe.slowest, "), all ", ours.all, " (", exe.all,
            ")");
    // How many come is chaotic: the party standing 0 to 3 higher over the
    // floor gave 2 to 12 of 20 (none in the exe's way); some do come.
    CHECK(ours.came > exe.came);
    CHECK(ours.away > 0);
    CHECK(ours.home > ours.away * 3 / 4);
}

TEST_CASE("World: in Goblinwatch monsters walk up an edge lower than their radius onto the ramp, as the exe" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& rules = mm6Ruleset();
    World world(maps.value(), rules.travel);
    world.setMonsterSpawn(
        {.rules = rules.spawn,
         .mapOf = [&](std::string_view file) { return catalog.value().mapStats().find(file); },
         .kinds = &catalog.value().monsterKinds(),
         .list = &catalog.value().monsters(),
         .sectorOf = [&world](Vec3 point) -> std::optional<std::size_t> {
             const auto* map = world.indoor();
             return map != nullptr ? mm6r::render::findSector(map->geometry, point) : std::nullopt;
         }});
    world.setMonsterActs(rules.monsterActs, [](std::uint16_t, mm6r::data::MonsterPose) { return 64; });
    REQUIRE(world.enterAtStart("d01.blv").ok());
    // A room's floor at 128 meets a stepped mound whose lowest edges are 43
    // and 50 higher, more than the party's step: the party stands up on it,
    // the goblins of the room below come at it, up an edge or within their
    // blow at its foot; none stays up in the air.
    Vec3 up(6830.0f, 4980.0f, 0.0f);
    const auto ramp = world.collider().floorUnder(up, 1.0e9f);
    REQUIRE(ramp.has_value());
    CHECK(*ramp > 128.0f + rules.movement.stepHeight);
    up.z = *ramp;
    auto placement = world.party();
    placement.position = up;
    world.placeParty(placement);
    const auto below = [&world] {
        std::size_t count = 0;
        for (const auto& monster : world.monsters()) {
            const Vec3 at = placeOf(monster);
            count += glm::length(mm6r::Vec2(at) - mm6r::Vec2(6800.0f, 5100.0f)) < 1500.0f && at.z == 128.0f
                         ? 1
                         : 0;
        }
        return count;
    };
    const auto before = below();
    REQUIRE(before > 0);
    bool came = false;
    for (int step = 0; step < 60 * 20 && !came; ++step) {
        world.placeParty(placement);
        REQUIRE(world.step({}, rules.movement, 1.0f / 60.0f).ok());
        for (const auto& monster : world.monsters()) {
            const Vec3 at = placeOf(monster);
            const float apart = glm::length(mm6r::Vec2(at) - mm6r::Vec2(up));
            came = came || (apart < 600.0f && at.z > 128.0f + rules.movement.stepHeight) ||
                   apart - static_cast<float>(monster.radius) <= rules.combat.meleeReach;
        }
    }
    CHECK(came);
    // Then, a while on, every monster near that stands, but those that fly,
    // stands on a floor.
    for (int step = 0; step < 60 * 10; ++step) {
        world.placeParty(placement);
        REQUIRE(world.step({}, rules.movement, 1.0f / 60.0f).ok());
    }
    const auto acts = world.monsterActs();
    for (std::size_t i = 0; i < world.monsters().size(); ++i) {
        const Vec3 at = placeOf(world.monsters()[i]);
        const auto* kind = catalog.value().monsterKinds().byNumber(world.monsters()[i].kind);
        if (glm::length(mm6r::Vec2(at) - mm6r::Vec2(up)) < 600.0f &&
            acts[i].state == mm6r::game::MonsterState::Standing && kind != nullptr && !kind->flies) {
            // Its place is whole units, the floor may slope between them.
            const auto floor = world.collider().floorUnder(at, at.z + 1.0f);
            REQUIRE(floor.has_value());
            CHECK(std::abs(*floor - at.z) <= 1.0f);
        }
    }
}

TEST_CASE(
    "World: a trapped chest clicked goes off and stays shut, its hurt by the distance, or is disarmed") {
    using mm6r::data::EvtOp;
    const auto chests = mm6r::rules::loadChestRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(chests.ok());
    const auto trappedWorld = [&chests](FakeMaps& maps) {
        maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
        mm6r::data::DlvChest chest;
        chest.flags = 1;
        maps.indoorMap.state.chests = {chest};
        std::vector<std::byte> bytes;
        addRecord(bytes, 5, 0, EvtOp::OpenChest, {0});
        maps.scripts.emplace_back(
            "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                         .strings = {}});
        auto world = std::make_unique<World>(maps, kTravel);
        REQUIRE(world->enter("d01.blv", {}).ok());
        world->setChestRules(chests.value());
        world->setTrapStats([](std::string_view) { return World::TrapStats{.lock = 10, .dice = 2}; });
        return world;
    };
    const Vec3 west(-1.0f, 0.0f, 0.0f);
    SUBCASE("near: the whole hurt, shut; then it opens") {
        FakeMaps maps;
        auto world = trappedWorld(maps);
        world->setDisarmValue([] { return 0; });
        REQUIRE(world->act({100.0f, 0.0f, 100.0f}, west, 384.0f));
        CHECK(world->openedChest() == nullptr);
        const auto bursts = world->takeTrapBursts();
        REQUIRE(bursts.size() == 1);
        CHECK(bursts[0].damage >= 7);
        CHECK(bursts[0].damage <= 45);
        REQUIRE(world->act({100.0f, 0.0f, 100.0f}, west, 384.0f));
        CHECK(world->openedChest() != nullptr);
        CHECK(world->takeTrapBursts().empty());
    }
    SUBCASE("twice the hand away: a quarter") {
        FakeMaps maps;
        auto world = trappedWorld(maps);
        REQUIRE(world->act({1024.0f, 0.0f, 100.0f}, west, 2000.0f));
        const auto bursts = world->takeTrapBursts();
        REQUIRE(bursts.size() == 1);
        CHECK(bursts[0].damage <= 45 / 4);
    }
    SUBCASE("past Expert 4's reach: nothing, and shut") {
        FakeMaps maps;
        auto world = trappedWorld(maps);
        REQUIRE(world->act({1700.0f, 0.0f, 100.0f}, west, 2000.0f));
        CHECK(world->takeTrapBursts().empty());
        CHECK(world->openedChest() == nullptr);
    }
    SUBCASE("disarmed: it opens at once") {
        FakeMaps maps;
        auto world = trappedWorld(maps);
        world->setDisarmValue([] { return 1000; });
        REQUIRE(world->act({100.0f, 0.0f, 100.0f}, west, 384.0f));
        CHECK(world->openedChest() != nullptr);
        CHECK(world->takeTrapBursts().empty());
        const auto reactions = world->takeReactions();
        REQUIRE(reactions.size() == 1);
        CHECK(reactions[0].second == "disarmed");
    }
    SUBCASE("opened by no click: no trap goes off (read from the exe)") {
        FakeMaps maps;
        auto world = trappedWorld(maps);
        world->runEvent(5);
        CHECK(world->openedChest() != nullptr);
        CHECK(world->takeTrapBursts().empty());
    }
}

TEST_CASE("World: a chest's trap going off ends the chest's event, which a disarmed one goes on with") {
    using mm6r::data::EvtOp;
    using mm6r::data::EvtVariable;
    constexpr int kQuestBits = static_cast<int>(EvtVariable::QuestBits);
    const auto chests = mm6r::rules::loadChestRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(chests.ok());
    FakeMaps maps;
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable);
    // Chest 1, trapped, till quest bit 52 is set, then chest 0 for good.
    mm6r::data::DlvChest after;
    mm6r::data::DlvChest trapped;
    trapped.flags = 1;
    trapped.type = 1;
    maps.indoorMap.state.chests = {after, trapped};
    std::vector<std::byte> bytes;
    addRecord(bytes, 5, 0, EvtOp::Compare, {kQuestBits, 52, 0, 0, 0, 4});
    addRecord(bytes, 5, 1, EvtOp::OpenChest, {1});
    addRecord(bytes, 5, 2, EvtOp::Set, {kQuestBits, 52, 0, 0, 0});
    addRecord(bytes, 5, 3, EvtOp::Exit, {0});
    addRecord(bytes, 5, 4, EvtOp::OpenChest, {0});
    maps.scripts.emplace_back(
        "d01", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "d01.evt").value(),
                                     .strings = {}});
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    world.setChestRules(chests.value());
    world.setTrapStats([](std::string_view) { return World::TrapStats{.lock = 10, .dice = 2}; });
    int disarm = 0;
    world.setDisarmValue([&disarm] { return disarm; });
    const auto click = [&world] { return world.act({100.0f, 0.0f, 100.0f}, {-1.0f, 0.0f, 0.0f}, 384.0f); };
    SUBCASE("gone off: the next click opens the same chest") {
        REQUIRE(click());
        CHECK(world.takeTrapBursts().size() == 1);
        CHECK(world.openedChest() == nullptr);
        CHECK_FALSE(world.hasQuestBit(52));
        REQUIRE(click());
    }
    SUBCASE("disarmed") {
        disarm = 1000;
        REQUIRE(click());
        CHECK(world.takeTrapBursts().empty());
    }
    REQUIRE(world.openedChest() != nullptr);
    CHECK(world.openedChest()->kind == 1);
    CHECK(world.hasQuestBit(52));
}

TEST_CASE("game: a chest of d16 whose trap went off still holds its quest item" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto chests = mm6r::rules::loadChestRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(chests.ok());
    World world(maps.value(), kTravel);
    world.setChestRules(chests.value());
    world.setTrapStats([](std::string_view) { return World::TrapStats{.lock = 10, .dice = 1}; });
    world.setDisarmValue([] { return 0; });
    REQUIRE(world.enter("d16.blv", {}).ok());
    // From in front of a face of the chest's event 36, at its middle.
    const auto click = [&world] {
        const auto& map = world.indoor()->geometry;
        return std::ranges::any_of(map.faceExtras, [&](const mm6r::data::BlvFaceExtra& extra) {
            const auto& face = map.faces.at(static_cast<std::size_t>(extra.face));
            if (extra.event != 36 || (face.attributes & mm6r::data::BlvFace::kClickable) == 0) {
                return false;
            }
            Vec3 centre(0.0f);
            for (const auto id : face.vertices) {
                const auto& v = map.vertices.at(id);
                centre += Vec3(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
            }
            centre /= static_cast<float>(face.vertices.size());
            const Vec3 normal = Vec3(static_cast<float>(face.normal[0]), static_cast<float>(face.normal[1]),
                                     static_cast<float>(face.normal[2])) /
                                65536.0f;
            return world.pointed(centre + (normal * 50.0f), -normal, 384.0f).event == std::optional(36) &&
                   world.act(centre + (normal * 50.0f), -normal, 384.0f);
        });
    };
    REQUIRE(click());
    CHECK(world.takeTrapBursts().size() == 1);
    CHECK(world.openedChest() == nullptr);
    CHECK_FALSE(world.hasQuestBit(52));
    REQUIRE(click());
    REQUIRE(world.openedChest() != nullptr);
    CHECK(std::ranges::any_of(world.openedChest()->items,
                              [](const auto& entry) { return entry.item.number == 508; }));
    CHECK(world.hasQuestBit(52));
}

TEST_CASE("saves: the goods of the shops of the original's saves go into the world and back unchanged" *
          doctest::skip(!mm6r::test::hasSaves())) {
    int shelves = 0;
    for (const auto& file : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (file.path().extension() != ".mm6") {
            continue;
        }
        const auto name = file.path().filename().string();
        CAPTURE(name);
        const auto save = mm6r::data::LodArchive::open(file.path());
        REQUIRE(save.ok());
        const auto bytes = save.value().data("party.bin");
        REQUIRE(bytes.ok());
        const auto before = mm6r::data::parsePartySave(bytes.value(), name);
        REQUIRE(before.ok());
        FakeMaps maps;
        World world(maps, kTravel);
        world.importGoods(before.value());
        mm6r::data::SavedParty after;
        world.exportGoods(after);
        CHECK(after.restockAt == before.value().restockAt);
        const auto same = [](const auto& one, const auto& other) {
            return one.number == other.number && one.bonus == other.bonus && one.special == other.special &&
                   one.charges == other.charges && one.flags == other.flags;
        };
        CHECK(std::ranges::equal(after.usualGoods, before.value().usualGoods, same));
        CHECK(std::ranges::equal(after.specialGoods, before.value().specialGoods, same));
        shelves += static_cast<int>(std::ranges::count_if(after.restockAt, [](auto due) { return due > 0; }));
    }
    MESSAGE(shelves, " shops with goods");
    CHECK(shelves > 0);
}

TEST_CASE(
    "World: the people go into a save and come out of it: houses, topics, news, who is with the party") {
    FakeMaps maps;
    maps.npcTable = mm6r::data::NpcTable::parse(
        mm6r::data::TabTable::parse("#\tName\tPic\tState\tFame\tRep\t2D\tProf\tJoin\tNews\tA\tB\tC\r\n"
                                    "1\tAnn\t5\t\t0\t0\t7\t2\t1\t1\t10\t11\t12\r\n"
                                    "2\tBob\t6\t\t0\t0\t7\t3\t1\t1\t20\t0\t0\r\n"
                                    "3\tCy\t7\t\t0\t0\t8\t4\t0\t0\t30\t0\t0\r\n",
                                    "NPCdata.txt")
            .value());
    auto people = mm6r::data::newPeople(maps.npcTable);
    people[1].flags = mm6r::data::SavedPerson::kWithParty; // hired: by the name
    people[2].house = 9;
    people[2].topics = {21, 0, 0};
    people[2].newsItem = 4;
    people[3].flags = mm6r::data::SavedPerson::kWithParty;

    World world(maps, kTravel);
    world.roster().hirelings[0] = mm6r::game::Hireling{.name = "Ann", .profession = 2, .npc = 0};
    world.importPeople(people);
    CHECK(world.roster().hirelings[0]->npc == 1);
    CHECK(world.roster().followers == std::vector<std::uint32_t>{3});
    const auto& bob = maps.npcTable.npcs()[1];
    CHECK(world.topicsOf(bob)[0] == 21);
    CHECK(world.newsOf(bob) == std::optional<std::size_t>{4});

    auto out = mm6r::data::newPeople(maps.npcTable);
    world.exportPeople(out);
    const bool same = out == people;
    CHECK(same);

    // Ann sent away is at home again.
    world.dismiss(0);
    world.exportPeople(out);
    CHECK(out[1].flags == 0);
}

namespace {

// Houses of the story on an outdoor map: event N lets the party into house N,
// event 60 into 600, the end of the game; the talk's event 30 moves person 12
// away.
FakeMaps storyMaps() {
    using mm6r::data::EvtOp;
    FakeMaps maps;
    const std::string middle(13, '\t');
    const auto house = [&middle](const std::string& number, const std::string& picture,
                                 const std::string& exit = "") {
        return number + "\t1\tHouse\tE3\t" + picture + "\tHouse " + number + "\t\t" + middle + exit + "\r\n";
    };
    maps.houseTable = mm6r::data::HouseTable::parse(
        mm6r::data::TabTable::parse(house("48", "1") + house("56", "1") + house("154", "20") +
                                        house("165", "1", "5\t49\t167\tEnter") + house("167", "1") +
                                        house("168", "1") + house("230", "1", "7\t47\t-2") +
                                        house("553", "1") + house("554", "1"),
                                    "2DEvents.txt")
            .value());
    std::vector<std::byte> bytes;
    for (const int number : {48, 56, 154, 165, 168, 230}) {
        addRecord(bytes, static_cast<std::uint16_t>(number), 0, EvtOp::SpeakInHouse, {number, 0, 0, 0});
    }
    addRecord(bytes, 60, 0, EvtOp::SpeakInHouse, {0x58, 2, 0, 0});
    maps.scripts.emplace_back(
        "oute3", mm6r::game::MapScript{.events = mm6r::data::EvtScript::parse(bytes, "oute3.evt").value(),
                                       .strings = {}});
    std::vector<std::byte> talk;
    addRecord(talk, 30, 0, EvtOp::MoveNpc, {12, 0, 0, 0, 0, 0, 0, 0});
    maps.talkScript = {.events = mm6r::data::EvtScript::parse(talk, "global.evt").value(), .strings = {}};
    return maps;
}

std::string storyMapOf(int number) {
    if (number == 49) {
        return "d01.blv";
    }
    return number == 47 ? "oute2.odm" : "";
}

} // namespace

TEST_CASE("World: a house that ends the game ends it once and is not entered") {
    const auto maps = storyMaps();
    World world(maps, kTravel);
    world.setStory(mm6Ruleset().story, storyMapOf);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.runEvent(60);
    CHECK(world.house() == nullptr);
    CHECK(world.takeEnding() == 600);
    CHECK_FALSE(world.takeEnding().has_value());
}

TEST_CASE("World: a house leads on to a map with its quest bit, or to a place of the sewer") {
    const auto maps = storyMaps();
    World world(maps, kTravel);
    world.setStory(mm6Ruleset().story, storyMapOf);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.houseExit().empty());
    world.runEvent(165);
    REQUIRE(world.house() != nullptr);
    CHECK(world.houseExit().empty());
    world.setQuestBits({167});
    CHECK(world.houseExit() == "d01.blv");
    world.leaveHouse();

    world.runEvent(230);
    CHECK(world.houseExit() == "oute2.odm");
    world.askHouseExit();
    CHECK(world.atEntrance());
    CHECK(world.passageDialog() == 7);
    CHECK(world.passageTarget() == "oute2.odm");
    world.leaveHouse(); // turned back
    CHECK_FALSE(world.atEntrance());
    CHECK(world.mapFile() == "oute3.odm");
    world.runEvent(230);
    world.askHouseExit();
    REQUIRE(world.goThrough().ok());
    CHECK(world.mapFile() == "oute2.odm");
    CHECK(world.house() == nullptr);
    CHECK(world.party().position.x == doctest::Approx(4234.0f));
    CHECK(world.party().position.y == doctest::Approx(13224.0f));
}

TEST_CASE("World: the bell carried into the library shows Archibald, who leaves once moved") {
    const auto maps = storyMaps();
    World world(maps, kTravel);
    world.setStory(mm6Ruleset().story, storyMapOf);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.runEvent(168);
    CHECK(world.houseFilm() == nullptr);
    world.leaveHouse();
    world.putAway(mm6r::rules::CharacterItem{.number = 461});
    world.runEvent(168);
    REQUIRE(world.houseFilm() != nullptr);
    CHECK(*world.houseFilm() == "archie");
    world.endHouseFilm();
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->number == 553);
    CHECK(world.houseFilm() == nullptr);
    world.talk(30);
    REQUIRE(world.houseFilm() != nullptr);
    CHECK(world.houseFilm()->empty()); // the house's own, to its end
    world.endHouseFilm();
    CHECK(world.house()->number == 554);
    CHECK(world.houseFilm() == nullptr);
}

TEST_CASE("World: the stables agree one by one, the last for all") {
    const auto maps = storyMaps();
    World world(maps, kTravel);
    world.setStory(mm6Ruleset().story, storyMapOf);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.runEvent(48);
    CHECK_FALSE(world.asksVote());
    world.setQuestBits({116, 148, 149, 150, 151, 152, 153, 154});
    CHECK(world.asksVote());
    world.agreeVote();
    CHECK(world.hasQuestBit(147));
    CHECK_FALSE(world.asksVote());
    CHECK_FALSE(world.hasQuestBit(117));
    world.leaveHouse();
    world.runEvent(56);
    CHECK(world.asksVote());
    world.agreeVote();
    CHECK(world.hasQuestBit(155));
    CHECK(world.hasQuestBit(117));
}

TEST_CASE("World: a beacon is set where the party stands, its entry with the points spent on it") {
    const FakeMaps maps;
    World world(maps, kTravel);
    REQUIRE(
        world.enter("oute3.odm", mm6r::game::Placement{.position = {10.0f, 20.0f, 0.0f}, .yaw = 1.0f}).ok());
    auto& caster = world.roster().characters[1];
    caster.spellPoints = 50;
    world.logAction(mm6r::game::Action::Joined);
    caster.spellPoints -= 30;
    world.setBeacon(1, 2, 5000);
    CHECK(lastLogged(world) == "beacon");
    CHECK(world.actionLog().entries().back().changes ==
          mm6r::game::PartyState{{"c1.beacon.2.expires", 5000}, {"c1.sp", 20}});
    REQUIRE(caster.beacons[2].has_value());
    CHECK(caster.beacons[2]->map == "oute3.odm");
    CHECK(caster.beacons[2]->at[0] == doctest::Approx(world.party().position.x));
    CHECK(caster.beacons[2]->yaw == doctest::Approx(1.0f));
}

TEST_CASE("World: a stable's vote and the month's pilgrimage have their entries in the log") {
    const auto maps = storyMaps();
    World world(maps, kTravel);
    world.setStory(mm6Ruleset().story, storyMapOf);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.runEvent(48);
    const auto& pilgrimage = mm6Ruleset().pilgrimage;
    world.setQuestBits({116, pilgrimage.prayed});
    world.clock().setTicks(1000);
    world.logAction(mm6r::game::Action::Joined);
    world.agreeVote();
    REQUIRE(world.hasQuestBit(147));
    CHECK(lastLogged(world) == "vote");
    CHECK(world.askPilgrimage(pilgrimage));
    CHECK(lastLogged(world) == "pilgrimage");
    // Asked again the same month nothing changes: no fact.
    const auto entries = world.actionLog().entries().size();
    CHECK(world.askPilgrimage(pilgrimage));
    CHECK(world.actionLog().entries().size() == entries);
}

TEST_CASE("World: the Seer gives back what was lost, one at a time") {
    const auto maps = storyMaps();
    World world(maps, kTravel);
    world.setStory(mm6Ruleset().story, storyMapOf);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    CHECK(world.askLost() == 0);
    world.setQuestBits({177, 181, 183});
    CHECK(world.askLost() == 544); // what the Hive needs, before all
    CHECK(world.askLost() == 505);
    CHECK(world.askLost() == 433);
    CHECK(world.askLost() == 0);
    CHECK(world.carries(505));
}

TEST_CASE("World: those of the worst name go to prison, not to the throne") {
    auto maps = storyMaps();
    maps.talkScript.strings.resize(174);
    maps.talkScript.strings[173] = "A year.";
    World world(maps, kTravel);
    world.setStory(mm6Ruleset().story, storyMapOf);
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.roster().characters[0].recovery = 100;
    world.roster().reputation = -999;
    world.runEvent(154);
    CHECK(world.house()->number == 154);
    world.leaveHouse();
    (void)world.takeMessages();
    world.roster().reputation = -1000;
    const auto day = world.clock().day();
    world.runEvent(154);
    REQUIRE(world.house() != nullptr);
    CHECK(world.house()->number == 167);
    CHECK(world.clock().day() == day + 336);
    CHECK(world.roster().reputation == 0);
    CHECK(world.roster().prisonTerms == 1);
    CHECK(world.roster().characters[0].recovery == 0);
    CHECK(world.roster().characters[1].hasAward(83));
    CHECK(said(world) == std::vector<std::string>{"A year."});
}

TEST_CASE(
    "World begins a new game with its gold and food, and the Seer gives back the letter it starts with") {
    const auto start = mm6r::rules::loadNewGame(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(start.ok());
    FakeMaps maps;
    World world(maps, kTravel);
    world.setStory(mm6Ruleset().story, {});
    world.beginGame(start.value());
    CHECK(world.roster().gold == start.value().gold);
    CHECK(world.roster().food == start.value().food);
    CHECK(world.hasQuestBit(81)); // the letter's first quest
    constexpr std::int32_t kLetter = 505;
    world.putAway(mm6r::rules::CharacterItem{.number = kLetter});
    CHECK(world.askLost() == 0); // not lost
    World lost(maps, kTravel);
    lost.setStory(mm6Ruleset().story, {});
    lost.beginGame(start.value());
    CHECK(lost.askLost() == kLetter);
    CHECK(lost.carries(kLetter));
}

TEST_CASE("World: the Reactor's death loses the game without the Ritual, else its map must be escaped") {
    for (const bool carried : {false, true}) {
        CAPTURE(carried);
        auto story = mm6Ruleset().story;
        story.reactor.death.kind = 1; // the monster of the map
        story.reactor.map = "oute3.odm";
        story.reactor.monsters = {{1, 1, 500, 600, 0}, {1, 1, 700, 600, 0}};
        WanderingWorld w({300, 0, 0}, 0, standsStill);
        w.world.setStory(story, {});
        w.world.roster().characters[0].conditions[0] = 5;
        if (carried) {
            w.world.putAway(mm6r::rules::CharacterItem{.number = 544});
        }
        REQUIRE(strikeUntilHit(w, 1000).killed);
        CHECK_FALSE(w.world.storyDoomed());
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        CHECK(w.world.hasQuestBit(180) == carried);
        if (!carried) {
            CHECK(w.world.takeEnding() == 601);
            CHECK(w.world.monsters().size() == 1);
            continue;
        }
        CHECK_FALSE(w.world.takeEnding().has_value());
        CHECK(w.world.monsters().size() == 3);
        CHECK(w.world.party().position.x == doctest::Approx(3328.0f));
        CHECK(w.world.roster().characters[0].conditions[0] == 0);
        // Leaving it now loses the game; once escaped it does not.
        CHECK(w.world.storyDoomed());
        REQUIRE(w.world.travel("oute2.odm", 1, Placement{}).ok());
        CHECK(w.world.mapFile() == "oute3.odm");
        CHECK(w.world.takeEnding() == 601);
        auto bits = w.world.questBits();
        bits.insert(237);
        w.world.setQuestBits(bits);
        CHECK_FALSE(w.world.storyDoomed());
        REQUIRE(w.world.travel("oute2.odm", 1, Placement{}).ok());
        CHECK(w.world.mapFile() == "oute2.odm");
        // A map of such a monster has it dead.
        CHECK(std::ranges::all_of(w.world.monsters(), [](const auto& m) { return m.hitPoints == 0; }));
    }
}

TEST_CASE("World: one with the party leaves it after a night") {
    auto maps = storyMaps();
    maps.npcTable = mm6r::data::NpcTable::parse(
        mm6r::data::TabTable::parse("13\tNicolai\t1\t0\t0\t0\t0\t0\t0\r\n", "NPCdata.txt").value());
    std::vector<std::byte> talk;
    addRecord(talk, 20, 0, mm6r::data::EvtOp::ShowMessage, {1, 0, 0, 0});
    maps.talkScript = {.events = mm6r::data::EvtScript::parse(talk, "global.evt").value(),
                       .strings = {"", "Gone."}};
    World world(maps, kTravel);
    world.setStory(mm6Ruleset().story, {});
    REQUIRE(world.enter("oute3.odm", {}).ok());
    world.setQuestBits({90});
    world.slept();
    REQUIRE(world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK(said(world).empty()); // not with the party
    REQUIRE(maps.npcTable.find(13) != nullptr);
    world.roster().followers.push_back(13);
    REQUIRE(world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK(said(world).empty());
    world.slept();
    REQUIRE(world.step({}, kMovement, 1.0f / 128.0f).ok());
    CHECK(said(world) == std::vector<std::string>{"Gone."});
}

TEST_CASE("game: the Hive's way out wins with the Ritual and loses without it" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    World world(maps.value(), kTravel);
    world.setStory(mm6Ruleset().story, {});
    REQUIRE(world.enterAtStart("Hive.Blv").ok());
    world.runEvent(60);
    CHECK_FALSE(world.takeEnding().has_value()); // the Queen lives
    world.setQuestBits({180, 202});
    CHECK(world.storyDoomed());
    world.runEvent(60);
    CHECK(world.takeEnding() == 601);
    world.putAway(mm6r::rules::CharacterItem{.number = 544});
    world.runEvent(60);
    CHECK(world.takeEnding() == 600);
    CHECK_FALSE(world.storyDoomed());
}

TEST_CASE("World: in the Abandoned Temple no bat flies out of its rooms" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& rules = mm6Ruleset();
    World world(maps.value(), rules.travel);
    const auto sectorOf = [&world](Vec3 point) -> std::optional<std::size_t> {
        const auto* map = world.indoor();
        return map != nullptr ? mm6r::render::findSector(map->geometry, point) : std::nullopt;
    };
    world.setMonsterSpawn(
        {.rules = rules.spawn,
         .mapOf = [&](std::string_view file) { return catalog.value().mapStats().find(file); },
         .kinds = &catalog.value().monsterKinds(),
         .list = &catalog.value().monsters(),
         .sectorOf = sectorOf});
    world.setMonsterActs(rules.monsterActs, [](std::uint16_t, mm6r::data::MonsterPose) { return 64; });
    REQUIRE(world.enterAtStart("d02.blv").ok());
    // The winding passage north of the first rooms, whose walls' outlines
    // run along an edge and back: the party before it, then in it.
    std::size_t flown = 0;
    std::set<std::size_t> out;
    for (const Vec3 place : {Vec3(16300, -14500, 264), Vec3(16470, -13340, 170)}) {
        const auto floor = world.collider().floorUnder(place, place.z);
        REQUIRE(floor);
        auto placement = world.party();
        placement.position = Vec3(place.x, place.y, *floor);
        for (int step = 0; step < 60 * 20; ++step) {
            world.placeParty(placement);
            REQUIRE(world.step({}, rules.movement, 1.0f / 60.0f).ok());
            for (std::size_t i = 0; i < world.monsters().size(); ++i) {
                const auto& monster = world.monsters()[i];
                if (monster.name.find("Bat") == std::string::npos ||
                    monster.position == monster.startPosition) {
                    continue;
                }
                ++flown;
                const Vec3 middle(0.0f, 0.0f, static_cast<float>(monster.height) / 2.0f);
                if (!sectorOf(placeOf(monster) + middle)) {
                    out.insert(i);
                }
            }
        }
    }
    CHECK(flown > 0);
    CHECK(out.empty());
}

TEST_CASE("World: a monster wounded and gone from its place is whole at its place as the party comes back" *
          doctest::skip(!mm6r::test::hasData())) {
    // Read from the exe (0x408f80, called as a map is loaded but not for a
    // save), and seen in the original's saves: the monsters fought are
    // back at their places, whole.
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& rules = mm6Ruleset();
    World world(maps.value(), rules.travel);
    const auto sectorOf = [&world](Vec3 point) -> std::optional<std::size_t> {
        const auto* map = world.indoor();
        return map != nullptr ? mm6r::render::findSector(map->geometry, point) : std::nullopt;
    };
    world.setMonsterSpawn(
        {.rules = rules.spawn,
         .mapOf = [&](std::string_view file) { return catalog.value().mapStats().find(file); },
         .kinds = &catalog.value().monsterKinds(),
         .list = &catalog.value().monsters(),
         .sectorOf = sectorOf});
    world.setMonsterActs(rules.monsterActs, [](std::uint16_t, mm6r::data::MonsterPose) { return 64; });
    REQUIRE(world.enterAtStart("d02.blv").ok());
    // The bats of the winding passage fly at the party standing before it.
    const Vec3 place(16300, -14500, 264);
    const auto floor = world.collider().floorUnder(place, place.z);
    REQUIRE(floor);
    auto placement = world.party();
    placement.position = Vec3(place.x, place.y, *floor);
    std::optional<std::size_t> bat;
    for (int step = 0; step < 60 * 20 && !bat; ++step) {
        world.placeParty(placement);
        REQUIRE(world.step({}, rules.movement, 1.0f / 60.0f).ok());
        for (std::size_t i = 0; i < world.monsters().size(); ++i) {
            const auto& monster = world.monsters()[i];
            if (monster.name.find("Bat") != std::string::npos && monster.hitPoints > 1 &&
                glm::length(placeOf(monster) - Vec3(monster.startPosition[0], monster.startPosition[1],
                                                    monster.startPosition[2])) > 200.0f) {
                bat = i;
                break;
            }
        }
    }
    REQUIRE(bat);
    const auto full = world.monsters()[*bat].hitPoints;
    auto beside = world.party();
    beside.position = placeOf(world.monsters()[*bat]);
    world.placeParty(beside);
    World::Blow blow;
    for (int i = 0; i < 50 && !blow.hit; ++i) {
        blow = world.strikeMonster(
            *bat, 1000, [](const mm6r::rules::Random&) { return 1; }, rules.combat, rules.characters);
    }
    REQUIRE(blow.hit);
    REQUIRE(world.monsters()[*bat].hitPoints < full);
    const auto start = world.monsters()[*bat].startPosition;
    REQUIRE(world.monsters()[*bat].position != start);
    // Out to New Sorpigal and back.
    REQUIRE(world.enterAtStart("oute3.odm").ok());
    REQUIRE(world.enterAtStart("d02.blv").ok());
    const auto& back = world.monsters()[*bat];
    CHECK(back.hitPoints == full);
    CHECK(back.position == start);
    CHECK(sectorOf(placeOf(back) + Vec3(0.0f, 0.0f, 1.0f)) == std::optional<std::size_t>(back.sector));
    CHECK(world.monsterActs()[*bat].state == mm6r::game::MonsterState::Standing);
}

TEST_CASE(
    "World: homeMonsters makes the able whole at their starts, facing the party, and everyone as hostile as "
    "its kind; the paralysed stay as they are") {
    // Read from the exe (0x408f80).
    WanderingWorld w({1000, 0, 0}, 0, {}, {}, 2);
    const auto& rules = mm6Ruleset();
    REQUIRE(w.world.monsters().size() == 2);
    for (int i = 0; i < 128 * 4; ++i) {
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
    }
    const auto full = w.world.monsters()[0].hitPoints;
    for (const std::size_t index : {std::size_t{0}, std::size_t{1}}) {
        auto beside = w.world.party();
        beside.position = placeOf(w.world.monsters()[index]);
        w.world.placeParty(beside);
        World::Blow blow;
        for (int i = 0; i < 50 && !blow.hit; ++i) {
            blow = w.world.strikeMonster(
                index, 1000, [](const mm6r::rules::Random&) { return 1; }, rules.combat, rules.characters);
        }
        REQUIRE(blow.hit);
        REQUIRE(w.world.monsters()[index].hitPoints < full);
        REQUIRE(w.world.monsters()[index].hostility != 0);
    }
    const std::array<std::size_t, 1> second{1};
    const auto paralyze = w.world.monsterActRules().spellSlots.at("paralyze");
    const auto ticks = static_cast<std::int64_t>(mm6r::game::GameClock::kTicksPerMinute);
    REQUIRE(w.world.layOn(second, {.slot = paralyze, .ticks = ticks}, std::nullopt, rules.combat).size() ==
            1);
    const auto held = w.world.monsters()[1];

    w.world.homeMonsters();

    const auto& able = w.world.monsters()[0];
    CHECK(able.hitPoints == full);
    CHECK(able.position == able.startPosition);
    CHECK(able.hostility == 0);
    CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Standing);
    const Vec3 to = w.world.party().position - placeOf(able);
    const int facing =
        static_cast<int>(std::lround(std::atan2(to.y, to.x) * 1024.0f / std::numbers::pi_v<float>));
    CHECK(std::abs(((static_cast<int>(able.yaw) - facing + 3072) % 2048) - 1024) <= 1);
    const auto& still = w.world.monsters()[1];
    CHECK(still.hitPoints == held.hitPoints);
    CHECK(still.position == held.position);
    CHECK(still.hostility == 0);
}

namespace {

// A world on oute3 of a save with monsters of MONSTERS.TXT numbers `kinds`
// at x of `xs` (the party at 0), all at peace, every kind of hostility 0
// but `hostileKind`, and the actions of rules/mm6.json.
struct WitnessWorld {
    FakeMaps maps;
    mm6r::data::MonsterList list;
    mm6r::data::MonsterTable kinds;
    World world;

    WitnessWorld(const std::vector<std::pair<int, std::int16_t>>& monsters, int hostileKind = 0)
        : world(maps, kTravel) {
        list = mm6r::data::MonsterList::parse(mm6r::test::monsterList({{.name = "PeasA", .standing = ""}}))
                   .value();
        std::string rows;
        for (const auto& [kind, x] : monsters) {
            rows += std::format("{}\tPeasA\tPeasant\t1\t100\t0\t5\t0\t0\tN\tShort\tNormal\t{}\r\n", kind,
                                kind == hostileKind ? 4 : 0);
        }
        const auto table = mm6r::data::TabTable::parse(rows, "MONSTERS.TXT");
        REQUIRE(table.ok());
        kinds = mm6r::data::MonsterTable::parse(table.value());
        maps.savedLand.header.at(4) = std::byte{1};
        for (const auto& [kind, x] : monsters) {
            mm6r::data::DlvMonster monster;
            monster.kind = static_cast<decltype(monster.kind)>(kind);
            monster.hitPoints = 100;
            monster.position = {x, 0, 0};
            maps.savedLand.monsters.push_back(monster);
        }
        world.setMonsterSpawn({.rules = {},
                               .mapOf = [](std::string_view) { return nullptr; },
                               .kinds = &kinds,
                               .list = &list,
                               .sectorOf = {}});
        std::ifstream file(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
        const std::string json((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        const auto rules = mm6r::rules::parseMonsterActs(json, "mm6.json");
        REQUIRE(rules.ok());
        world.setMonsterActs(rules.value(), [](std::uint16_t, mm6r::data::MonsterPose) { return 64; });
        world.seed(7);
        REQUIRE(world.enter("oute3.odm", {}).ok());
        REQUIRE(world.monsters().size() == monsters.size());
    }

    // The first monster struck until hit, for `damage`.
    World::Blow strike(int damage) {
        const auto& rules = mm6Ruleset();
        World::Blow blow;
        for (int i = 0; i < 20 && !blow.hit; ++i) {
            blow = world.strikeMonster(
                0, 1000, [damage](const mm6r::rules::Random&) { return damage; }, rules.combat,
                rules.characters);
        }
        return blow;
    }

    [[nodiscard]] std::vector<int> hostility() const {
        std::vector<int> out;
        for (const auto& monster : world.monsters()) {
            out.push_back(monster.hostility);
        }
        return out;
    }
};

} // namespace

TEST_CASE(
    "World: a peaceful monster hurt or slain costs the reputation, and those of its family near see it, "
    "as the exe") {
    const auto& seen = mm6Ruleset().monsterActs.witnesses;
    REQUIRE(seen.has_value());
    CHECK(seen->reach == doctest::Approx(4096.0f));
    CHECK(seen->hurt == 50);
    CHECK(seen->slain == 100);

    // Hurt: hostile, the reputation 50 less; of its family (kinds 1 to 3)
    // one 4000 off sees it, one 4200 off does not; another family does not.
    {
        WitnessWorld w({{1, 300}, {2, 4300}, {3, 4500}, {4, 400}});
        REQUIRE(w.strike(10).damage == 10);
        CHECK(w.hostility() == std::vector<int>{4, 4, 0, 0});
        CHECK(w.world.roster().reputation == -50);
        // Hurt again, hostile already: no more off the reputation.
        REQUIRE(w.strike(10).damage == 10);
        CHECK(w.world.roster().reputation == -50);
    }
    // Slain: the reputation 100 less (not 50 more) for a kind at peace, and
    // those near see it; a kind hostile of itself costs nothing.
    {
        WitnessWorld w({{1, 300}, {2, 1000}});
        REQUIRE(w.strike(100).killed);
        CHECK(w.hostility().at(1) == 4);
        CHECK(w.world.roster().reputation == -100);
    }
    {
        WitnessWorld w({{1, 300}, {2, 1000}}, 1);
        REQUIRE(w.strike(100).killed);
        CHECK(w.hostility().at(1) == 4);
        CHECK(w.world.roster().reputation == 0);
    }
    // The peasants of the families 40, 41 and 44 (kinds 121, 124, 133) see
    // each other's; 42 (kind 127) is not of them, as the exe has it.
    {
        WitnessWorld w({{121, 300}, {124, 1000}, {133, 1000}, {127, 1000}});
        REQUIRE(w.strike(10).damage == 10);
        CHECK(w.hostility() == std::vector<int>{4, 4, 4, 0});
    }
    {
        WitnessWorld w({{127, 300}, {121, 1000}, {128, 1000}});
        REQUIRE(w.strike(10).damage == 10);
        CHECK(w.hostility() == std::vector<int>{4, 0, 4});
    }
}

TEST_CASE("World: a monster of a kind that leaves no body is gone once dead, its item left on the ground, "
          "as the exe") {
    for (const bool body : {false, true}) {
        WanderingWorld w({300, 0, 0}, 4, {}, {}, 1, "0", "0", 77);
        w.maps.itemTable = mm6r::data::ItemTable::parse(
            mm6r::data::TabTable::parse("77\tgem\tGem\t0\t\t\t\t\t\t\tGem\t800\r\n", "ITEMS.TXT").value());
        w.world.setBodies([body](std::uint16_t) { return body; });
        const Vec3 at = placeOf(w.world.monsters()[0]);
        REQUIRE(strikeUntilHit(w, 100).killed);
        for (int i = 0; i < 128; ++i) {
            REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        }
        const auto marks = w.world.mapMarks(false);
        const bool dead = std::ranges::any_of(
            marks, [](const World::MapMark& mark) { return mark.kind == World::MapMark::Kind::Dead; });
        if (body) {
            CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Dead);
            CHECK(dead);
            CHECK(w.world.groundItems().empty());
            continue;
        }
        CHECK(w.world.monsterActs()[0].state == mm6r::game::MonsterState::Removed);
        CHECK_FALSE(dead);
        REQUIRE(w.world.groundItems().size() == 1);
        CHECK(w.world.groundItems()[0].item.number == 77);
        CHECK(w.world.groundItems()[0].kind == 800);
        CHECK(w.world.groundItems()[0].position.x == doctest::Approx(at.x));
    }
}

TEST_CASE("World leads the party's shot at a monster on the move to meet it as it goes, once, as it leaves") {
    for (const bool leads : {true, false}) {
        auto combat = mm6Ruleset().combat;
        REQUIRE(combat.leadShots);
        combat.leadShots = leads;
        WanderingWorld w({2000, 1000, 0}, 0);
        w.world.placeParty({.position = {0.0f, 0.0f, 0.0f}});
        REQUIRE(w.untilWalking());
        REQUIRE(w.world.step({}, kMovement, 1.0f / 128.0f).ok());
        const Vec3 motion = w.world.monsterMotion(0);
        REQUIRE(glm::length(motion) > 0.0f);
        const auto& monster = w.world.monsters()[0];
        const Vec3 at =
            placeOf(monster) + Vec3(0.0f, 0.0f, combat.aimHeight * static_cast<float>(monster.height));
        const Vec3 from(0.0f, 0.0f, combat.arrowHeight * kMovement.height);
        const auto* arrow = w.maps.objectKinds.byId(combat.arrow);
        REQUIRE(arrow != nullptr);
        w.world.shoot(
            0, Vec3(0.0f, 1.0f, 0.0f), 1, 1000, [](const mm6r::rules::Random&, int) { return 1; }, combat,
            mm6Ruleset().characters, kMovement);
        REQUIRE(w.world.missiles().size() == 1);
        const Vec3 went = glm::normalize(w.world.missiles()[0].velocity);
        const Vec3 meant = glm::normalize(
            (leads ? mm6r::game::leadPoint(from, static_cast<float>(arrow->speed), at, motion) : at) - from);
        CHECK(glm::dot(went, meant) == doctest::Approx(1.0f));
        if (leads) {
            CHECK(glm::dot(went, glm::normalize(at - from)) < 0.99999f); // not at where it is
        }
    }
}

TEST_CASE("game: the trigger drinks from New Sorpigal's fountain however far down the party looks, at once" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    // Where the user stood at its rim (F6), the water below the middle of
    // the view, or above it looked down upon.
    constexpr float kFullTurn = 2.0f * std::numbers::pi_v<float>;
    const float yaw = 548.0f / 2048.0f * kFullTurn;
    const float up = std::tan(0.9075712f / 2.0f);
    constexpr float kAspect = 16.0f / 9.0f;
    for (int degrees = 0; degrees >= -60; degrees -= 10) {
        CAPTURE(degrees);
        World world(maps.value(), kTravel);
        REQUIRE(world.enterAtStart("OutE3.Odm").ok());
        (void)said(world);
        const float pitch = static_cast<float>(degrees) / 360.0f * kFullTurn;
        const Vec3 forward(std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch));
        const Vec3 right = glm::normalize(glm::cross(forward, Vec3(0.0f, 0.0f, 1.0f)));
        const World::TriggerView view{.eye = {-9682.0f, -7504.0f, 320.0f},
                                      .forward = forward,
                                      .right = right,
                                      .above = glm::cross(right, forward),
                                      .across = up * kAspect,
                                      .up = up,
                                      .down = up};
        const auto began = std::chrono::steady_clock::now();
        CHECK(world.actNearest(view, 512.0f));
        const auto took = std::chrono::steady_clock::now() - began;
        // Fast enough to be held in a fight (a debug build, many times a release's).
        CHECK(std::chrono::duration_cast<std::chrono::milliseconds>(took).count() < 20);
        // Held, it drinks nothing: the fountain is the map's.
        CHECK_FALSE(world.actNearest(view, 512.0f, World::Nearest::Lying));
    }
}

TEST_CASE("World: the trigger takes what lies nearest the party, wherever in the view") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(0);
    // Looking west from 600: a bow at 400 well to the side, one at 300 ahead.
    maps.indoorMap.state.objects = {groundItem(12, 42, {300, 0, 0}), groundItem(12, 42, {400, 150, 0})};
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("42\tbow1\tLongbow\t100\t\t\t\t\t\t\tBow\t12\r\n", "ITEMS.TXT").value());
    maps.objectKinds = objectKind(12);
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    const World::TriggerView westward{.eye = {600.0f, 0.0f, 170.0f}, .forward = {-1.0f, 0.0f, 0.0f}};
    CHECK(world.actNearest(westward, 512.0f));
    REQUIRE(world.groundItems().size() == 1);
    CHECK(world.groundItems()[0].position.x == doctest::Approx(300.0f)); // the one at the side went first
}

TEST_CASE("World: the trigger takes an item before a door nearer the middle; held, never the door") {
    FakeMaps maps;
    maps.indoorMap = doorRoom(mm6r::data::BlvFace::kClickable); // the door at x = 0, event 5
    maps.scripts.emplace_back("d01", doorScript());
    // Looking west at the door from 300: a bow at the side of the view.
    maps.indoorMap.state.objects = {groundItem(12, 42, {150, 100, 0})};
    maps.itemTable = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("42\tbow1\tLongbow\t100\t\t\t\t\t\t\tBow\t12\r\n", "ITEMS.TXT").value());
    maps.objectKinds = objectKind(12);
    World world(maps, kTravel);
    REQUIRE(world.enter("d01.blv", {}).ok());
    const World::TriggerView westward{.eye = {300.0f, 0.0f, 160.0f}, .forward = {-1.0f, 0.0f, 0.0f}};
    CHECK(world.actNearest(westward, 512.0f));
    CHECK(world.groundItems().empty());
    CHECK(world.doors()->state(0) != mm6r::game::DoorState::Opening);
    // Nothing left lying: held, the door stays shut.
    CHECK_FALSE(world.actNearest(westward, 512.0f, World::Nearest::Lying));
    CHECK(world.doors()->state(0) != mm6r::game::DoorState::Opening);
    // A press of its own opens it.
    CHECK(world.actNearest(westward, 512.0f));
    CHECK(world.doors()->state(0) == mm6r::game::DoorState::Opening);
}

TEST_CASE(
    "World: the line that wakes a monster passes over a table in its room and through a doorway, not a wall "
    "(Silver Helm Stronghold)" *
    doctest::skip(!mm6r::test::hasData())) {
    const auto maps = mm6r::game::LodMapSource::open(*mm6r::test::dataPath());
    REQUIRE(maps.ok());
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& rules = mm6Ruleset();
    World world(maps.value(), rules.travel);
    const auto sectorOf = [&world](Vec3 point) -> std::optional<std::size_t> {
        const auto* map = world.indoor();
        return map != nullptr ? mm6r::render::findSector(map->geometry, point) : std::nullopt;
    };
    world.setMonsterSpawn(
        {.rules = rules.spawn,
         .mapOf = [&](std::string_view file) { return catalog.value().mapStats().find(file); },
         .kinds = &catalog.value().monsterKinds(),
         .list = &catalog.value().monsters(),
         .sectorOf = sectorOf});
    REQUIRE(world.enterAtStart("d12.blv").ok());
    const auto& geometry = world.indoor()->geometry;
    const auto centreOf = [&](const mm6r::data::BlvFace& face) {
        Vec3 sum(0.0f);
        for (const auto id : face.vertices) {
            const auto& v = geometry.vertices[id];
            sum += Vec3(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
        }
        return sum / static_cast<float>(face.vertices.size());
    };
    const auto normalOf = [](const mm6r::data::BlvFace& face) {
        return glm::normalize(Vec3(static_cast<float>(face.normal[0]), static_cast<float>(face.normal[1]),
                                   static_cast<float>(face.normal[2])));
    };
    // Something low in a room: two of its monsters' eyes in one sector a
    // face hides from each other; the wake line passes.
    const Vec3 lift(0.0f, 0.0f, 50.0f);
    bool overLow = false;
    const auto& monsters = world.monsters();
    for (std::size_t a = 0; a < monsters.size() && !overLow; ++a) {
        for (std::size_t b = 0; b < monsters.size() && !overLow; ++b) {
            const auto placeOf = [](const auto& m) {
                return Vec3(static_cast<float>(m.position[0]), static_cast<float>(m.position[1]),
                            static_cast<float>(m.position[2]));
            };
            const Vec3 from = placeOf(monsters[a]) + lift;
            const Vec3 to = placeOf(monsters[b]) + lift;
            const auto sector = sectorOf(from);
            if (a != b && sector && sector == sectorOf(to) && !world.collider().clear(from, to)) {
                CHECK(world.throughPortals(from, *sector, to));
                overLow = true;
            }
        }
    }
    CHECK(overLow);
    // Through a doorway (a portal) either way; through a wall into another
    // sector, not.
    bool doorway = false;
    bool wall = false;
    for (const auto& face : geometry.faces) {
        if (face.vertices.size() < 3) {
            continue;
        }
        const Vec3 centre = centreOf(face);
        const Vec3 normal = normalOf(face);
        if (face.portal() && !doorway && std::abs(normal.z) < 0.1f) {
            const Vec3 front = centre + (normal * 16.0f);
            const Vec3 back = centre - (normal * 16.0f);
            const auto one = sectorOf(front);
            const auto two = sectorOf(back);
            if (one && two && one != two) {
                CHECK(world.throughPortals(front, *one, back));
                CHECK(world.throughPortals(back, *two, front));
                doorway = true;
            }
        } else if (!face.portal() && !wall && std::abs(normal.z) < 0.1f) {
            const Vec3 front = centre + (normal * 16.0f);
            const Vec3 beyond = centre - (normal * 64.0f);
            const auto one = sectorOf(front);
            const auto two = sectorOf(beyond);
            if (one && two && one != two && std::cmp_equal(*one, face.sector) &&
                !world.collider().clear(front, beyond)) {
                CHECK_FALSE(world.throughPortals(front, *one, beyond));
                wall = true;
            }
        }
    }
    CHECK(doorway);
    CHECK(wall);
}
