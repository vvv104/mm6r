#include "mm6r/assets/indoor_sprites.h"

#include <doctest/doctest.h>
#include <glm/ext/scalar_constants.hpp>

#include <optional>
#include <ostream>
#include <vector>

#include "support/object_tables.h"

using mm6r::Vec3;
using mm6r::assets::SpritePlacement;
using mm6r::assets::spriteView;

namespace {

constexpr float kPi = glm::pi<float>();

struct Tables {
    mm6r::data::SpriteFrameTable frames;
    mm6r::data::DecorationList decorations;
    mm6r::data::MonsterList monsters;
};

// "lamp": two single-image frames of 2 units; "rat1st": one frame with 8
// views, mirrored for views 5-7, half size.
Tables tables() {
    using mm6r::data::SpriteFrame;
    auto frames = mm6r::data::SpriteFrameTable::parse(mm6r::test::spriteFrameTable({
        {.group = "lamp",
         .sprite = "lamp0",
         .flags =
             SpriteFrame::kFirst | SpriteFrame::kHasMore | SpriteFrame::kSingleImage | SpriteFrame::kLuminous,
         .palette = 12,
         .time = 2},
        {.group = "",
         .sprite = "lamp1",
         .flags = SpriteFrame::kSingleImage | SpriteFrame::kLuminous | SpriteFrame::kCentred,
         .palette = 12,
         .time = 2},
        {.group = "rat1st",
         .sprite = "rat1st",
         .flags = SpriteFrame::kFirst | 0xE000,
         .scale = 0x8000,
         .palette = 40,
         .time = 4},
    }));
    auto decorations = mm6r::data::DecorationList::parse(mm6r::test::decorationList({
        {.name = "Start", .spriteFrame = 0, .flags = mm6r::data::DecorationDesc::kMarker},
        {.name = "Lamp", .spriteFrame = 0, .lightRadius = 256},
    }));
    auto monsters =
        mm6r::data::MonsterList::parse(mm6r::test::monsterList({{.name = "RatA", .standing = "rat1st"}}));
    REQUIRE(frames.ok());
    REQUIRE(decorations.ok());
    REQUIRE(monsters.ok());
    return {std::move(frames).value(), std::move(decorations).value(), std::move(monsters).value()};
}

mm6r::data::BlvDecoration decoration(std::string name, std::int32_t x, std::int32_t y, std::int32_t z,
                                     std::int32_t rotation) {
    mm6r::data::BlvDecoration d;
    d.name = std::move(name);
    d.position = {x, y, z};
    d.rotation = rotation;
    return d;
}

} // namespace

TEST_CASE("buildIndoorSprites places decorations and monsters with their sprite groups") {
    const auto t = tables();
    mm6r::data::BlvMap map;
    map.decorations = {decoration("Start", 0, 0, 0, 0), decoration("LAMP", 100, 200, 30, 512),
                       decoration("Unknown", 5, 5, 5, 0)};
    map.sectors.resize(5);
    map.sectors[2].darkness = 22;
    map.sectors[4].darkness = 9;
    mm6r::data::DlvMap state;
    state.monsters.resize(1);
    state.monsters[0].name = "Big Rat";
    state.monsters[0].kind = 1;
    state.monsters[0].position = {300, 0, -16};
    state.monsters[0].yaw = 1024;
    state.monsters[0].sector = 4;
    const auto sectorOf = [](Vec3 p) -> std::optional<std::size_t> {
        return p.x < 200.0f ? std::optional<std::size_t>{2} : std::nullopt;
    };

    const auto sprites =
        mm6r::assets::buildIndoorSprites(map, &state, t.decorations, t.monsters, t.frames, sectorOf);
    REQUIRE(sprites.size() == 2);
    const auto& lamp = sprites[0];
    CHECK(lamp.kind == SpritePlacement::Kind::Decoration);
    CHECK(lamp.name == "Lamp");
    CHECK(lamp.position.y == doctest::Approx(200.0f));
    CHECK(lamp.position.z == doctest::Approx(30.0f));
    CHECK(lamp.yaw == doctest::Approx(kPi / 2.0f));
    CHECK(lamp.firstFrame == 0);
    CHECK(lamp.sector == 2);
    CHECK(lamp.darkness == doctest::Approx(22.0f));
    CHECK(lamp.lightRadius == doctest::Approx(256.0f));

    const auto& rat = sprites[1];
    CHECK(rat.kind == SpritePlacement::Kind::Monster);
    CHECK(rat.name == "Big Rat");
    CHECK(rat.position.x == doctest::Approx(300.0f));
    CHECK(rat.position.z == doctest::Approx(-16.0f));
    CHECK(rat.yaw == doctest::Approx(kPi));
    CHECK(rat.firstFrame == 2);
    CHECK(rat.sector == 4);
    CHECK(rat.darkness == doctest::Approx(9.0f));
    CHECK(rat.lightRadius == doctest::Approx(0.0f));
    // Its standing pose's group found, the poses of no group none.
    CHECK(rat.poses[0] == std::optional<std::size_t>(2));
    CHECK_FALSE(rat.poses[1].has_value());
    CHECK_FALSE(rat.seconds.has_value());

    // Only the lamp gives light.
    const auto lights = mm6r::assets::spriteLights(sprites);
    REQUIRE(lights.size() == 1);
    CHECK(lights[0].position.x == doctest::Approx(100.0f));
    CHECK(lights[0].radius == doctest::Approx(256.0f));
    CHECK(lights[0].brightness == doctest::Approx(31.0f));
    CHECK(lights[0].sector == 2);

    CHECK(mm6r::assets::buildIndoorSprites(map, nullptr, t.decorations, t.monsters, t.frames, sectorOf)
              .size() == 1);
}

TEST_CASE("buildObjectSprites places the items on the ground with the sprites of their kinds") {
    const auto t = tables();
    // dobjlist.bin: kind 70 drawn with the group starting at frame 2, kind 71 with none.
    std::vector<std::byte> bytes(4 + (2 * 52));
    bytes[0] = std::byte{2};
    bytes[4 + 32] = std::byte{70};
    bytes[4 + 40] = std::byte{2};
    bytes[4 + 52 + 32] = std::byte{71};
    bytes[4 + 52 + 40] = std::byte{200};
    const auto kinds = mm6r::data::ObjectList::parse(bytes);
    REQUIRE(kinds.ok());
    mm6r::data::BlvMap map;
    map.sectors.resize(3);
    map.sectors[2].darkness = 9;
    const std::vector<mm6r::assets::ObjectSprite> objects{
        {.position = Vec3(1.0f, 2.0f, 3.0f), .kind = 70, .sector = 2, .yaw = 1.5f},
        {.position = Vec3(0.0f), .kind = 71, .sector = 0}, // its frame is past the table
        {.position = Vec3(0.0f), .kind = 5, .sector = 0},  // no such kind
    };
    const auto indoor = mm6r::assets::buildObjectSprites(objects, kinds.value(), t.frames, &map);
    REQUIRE(indoor.size() == 1);
    CHECK(indoor[0].kind == SpritePlacement::Kind::Object);
    CHECK(indoor[0].position == Vec3(1.0f, 2.0f, 3.0f));
    CHECK(indoor[0].firstFrame == 2);
    CHECK(indoor[0].yaw == doctest::Approx(1.5f));
    CHECK(indoor[0].sector == 2);
    CHECK(indoor[0].darkness == doctest::Approx(9.0f));
    const auto outdoor = mm6r::assets::buildObjectSprites(objects, kinds.value(), t.frames, nullptr);
    REQUIRE(outdoor.size() == 1);
    CHECK(outdoor[0].darkness == doctest::Approx(0.0f));
}

TEST_CASE("spriteView counts views clockwise from the front") {
    const Vec3 origin(0.0f);
    CHECK(spriteView(origin, 0.0f, {100.0f, 0.0f, 50.0f}) == 0);
    CHECK(spriteView(origin, 0.0f, {100.0f, 30.0f, 0.0f}) == 0);
    CHECK(spriteView(origin, 0.0f, {100.0f, -100.0f, 0.0f}) == 1);
    CHECK(spriteView(origin, 0.0f, {0.0f, -100.0f, 0.0f}) == 2);
    CHECK(spriteView(origin, 0.0f, {-100.0f, 0.0f, 0.0f}) == 4);
    CHECK(spriteView(origin, 0.0f, {100.0f, 100.0f, 0.0f}) == 7);
    CHECK(spriteView(origin, kPi / 2.0f, {0.0f, 100.0f, 0.0f}) == 0);
    CHECK(spriteView({10.0f, 10.0f, 0.0f}, kPi, {0.0f, 10.0f, 0.0f}) == 0);
}

TEST_CASE("spriteImage picks the frame by time and the image by view") {
    const auto t = tables();
    auto image = mm6r::assets::spriteImage(t.frames, 0, 0.0, 3);
    CHECK(image.sprite == "lamp0");
    CHECK_FALSE(image.mirrored);
    CHECK(image.paletteId == 12);
    CHECK(image.scale == doctest::Approx(1.0f));
    CHECK(image.luminous);
    CHECK_FALSE(image.centred);
    CHECK(mm6r::assets::spriteImage(t.frames, 0, 0.125, 3).sprite == "lamp1"); // 2 units at 16 per second
    CHECK(mm6r::assets::spriteImage(t.frames, 0, 0.125, 3).centred);
    CHECK(mm6r::assets::spriteImage(t.frames, 0, 0.25, 3).sprite == "lamp0");

    image = mm6r::assets::spriteImage(t.frames, 2, 1.0, 5);
    CHECK(image.sprite == "rat1st3");
    CHECK(image.mirrored);
    CHECK(image.paletteId == 40);
    CHECK(image.scale == doctest::Approx(0.5f));
    CHECK_FALSE(image.luminous);
    CHECK(mm6r::assets::spriteImage(t.frames, 2, 1.0, 0).sprite == "rat1st0");
}

TEST_CASE("buildMonsterSprites places the monsters that came since the map was loaded") {
    const auto t = tables();
    std::vector<mm6r::data::DlvMonster> monsters(3);
    for (auto& monster : monsters) {
        monster.kind = 1;
        monster.sector = 1;
    }
    monsters[2].position = {500, 600, 0};
    mm6r::data::BlvMap map;
    map.sectors.resize(2);
    map.sectors[1].darkness = 7;
    const auto in = mm6r::assets::buildMonsterSprites(&map, monsters, t.monsters, t.frames, 1);
    REQUIRE(in.size() == 2);
    CHECK(in[0].monster == 1); // its index in the map's state
    CHECK(in[1].monster == 2);
    CHECK(in[1].position.x == doctest::Approx(500.0f));
    CHECK(in[1].darkness == doctest::Approx(7.0f));
    const auto out = mm6r::assets::buildMonsterSprites(nullptr, monsters, t.monsters, t.frames, 2);
    REQUIRE(out.size() == 1);
    CHECK(out[0].darkness == doctest::Approx(0.0f));
    CHECK(mm6r::assets::buildMonsterSprites(nullptr, monsters, t.monsters, t.frames, 3).empty());
}

TEST_CASE("buildOutdoorSprites places the decorations and monsters of an outdoor map") {
    const auto t = tables();
    mm6r::data::OdmMap map;
    map.decorations = {decoration("Lamp", -2000, 3000, 64, 0), decoration("Start", 0, 0, 0, 0)};
    mm6r::data::DdmMap state;
    state.monsters.resize(1);
    state.monsters[0].name = "Rat";
    state.monsters[0].kind = 1;
    state.monsters[0].position = {500, 600, 0};

    const auto sprites = mm6r::assets::buildOutdoorSprites(map, &state, t.decorations, t.monsters, t.frames);
    REQUIRE(sprites.size() == 2);
    CHECK(sprites[0].name == "Lamp");
    CHECK(sprites[0].position.x == doctest::Approx(-2000.0f));
    CHECK(sprites[0].sector == 0);
    CHECK(sprites[0].darkness == doctest::Approx(0.0f));
    CHECK(sprites[1].kind == SpritePlacement::Kind::Monster);
    CHECK(sprites[1].position.y == doctest::Approx(600.0f));
    CHECK(mm6r::assets::buildOutdoorSprites(map, nullptr, t.decorations, t.monsters, t.frames).size() == 1);
}
