#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/smacker_video.h"
#include "mm6r/ui/paper_doll.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "support/blv_writer.h"
#include "support/data_path.h"
#include "support/dlv_writer.h"
#include "support/lod_builder.h"
#include "support/object_tables.h"
#include "support/odm_writer.h"
#include "support/temp_dir.h"
#include "support/zlib_util.h"

using mm6r::assets::AssetCatalog;
using mm6r::core::Rgba8;
using mm6r::test::LodBuilder;
using mm6r::test::TempDir;
using Kind = AssetCatalog::Kind;

namespace {

// Uncompressed 1-level image whose pixels are all `index`, with a grey
// palette.
std::vector<std::byte> image(std::string_view name, std::uint16_t width, std::uint16_t height,
                             std::uint8_t index) {
    const std::uint32_t size = std::uint32_t{width} * height;
    auto entry = LodBuilder::headerEntry(name, size, size, width, height, 0, 0);
    entry.insert(entry.end(), size, static_cast<std::byte>(index));
    for (int i = 0; i < 256; ++i) {
        entry.insert(entry.end(), 3, static_cast<std::byte>(i));
    }
    return entry;
}

// Palette whose colour 10 is `color`, every other colour black.
std::vector<std::byte> palette(std::string_view name, Rgba8 color) {
    auto entry = LodBuilder::paletteEntry(name);
    entry[48 + 30] = static_cast<std::byte>(color.r);
    entry[48 + 31] = static_cast<std::byte>(color.g);
    entry[48 + 32] = static_cast<std::byte>(color.b);
    return entry;
}

// dsft.bin with one group "gobsta" of two frames (times 2, 3), stored as an
// icons.lod file entry.
std::vector<std::byte> frameTable() {
    std::vector<std::byte> table(8 + (2 * 56) + 2);
    LodBuilder::write32(table, 0, 2);
    LodBuilder::write32(table, 4, 1);
    const std::string_view group = "gobsta";
    for (std::size_t i = 0; i < group.size(); ++i) {
        table[8 + i] = static_cast<std::byte>(group[i]);
    }
    for (std::size_t f = 0; f < 2; ++f) {
        const std::size_t at = 8 + (56 * f);
        table[at + 12] = static_cast<std::byte>('g');
        table[at + 13] = static_cast<std::byte>('o');
        table[at + 14] = static_cast<std::byte>('b');
        LodBuilder::write16(table, at + 44, f == 0 ? 0x0005 : 0x0010); // first + more; single image
        LodBuilder::write16(table, at + 48, 2);
        LodBuilder::write16(table, at + 52, static_cast<std::uint16_t>(2 + f));
    }
    LodBuilder::write16(table, 8 + (2 * 56), 0);
    auto entry = LodBuilder::headerEntry("dsft.bin", 0, static_cast<std::uint32_t>(table.size()), 0, 0, 0, 0);
    entry.insert(entry.end(), table.begin(), table.end());
    return entry;
}

// dtft.bin with one animated texture: "wtrtyl" then "Bark", stored as an
// icons.lod file entry.
std::vector<std::byte> textureFrameTable() {
    std::vector<std::byte> table(4 + (2 * 20));
    LodBuilder::write32(table, 0, 2);
    const std::array<std::string_view, 2> names{"wtrtyl", "Bark"};
    for (std::size_t f = 0; f < names.size(); ++f) {
        const std::size_t at = 4 + (20 * f);
        for (std::size_t i = 0; i < names[f].size(); ++i) {
            table[at + i] = static_cast<std::byte>(names[f][i]);
        }
        LodBuilder::write16(table, at + 14, 4);
        LodBuilder::write16(table, at + 18, f == 0 ? 3 : 0); // first + more, then last
    }
    auto entry = LodBuilder::headerEntry("dtft.bin", 0, static_cast<std::uint32_t>(table.size()), 0, 0, 0, 0);
    entry.insert(entry.end(), table.begin(), table.end());
    return entry;
}

// A descriptor table stored unpacked as an icons.lod file entry.
std::vector<std::byte> tableEntry(std::string_view name, const std::vector<std::byte>& table) {
    auto entry = LodBuilder::headerEntry(name, 0, static_cast<std::uint32_t>(table.size()), 0, 0, 0, 0);
    entry.insert(entry.end(), table.begin(), table.end());
    return entry;
}

// games.lod entry: u32 packed size, u32 unpacked size, zlib stream.
std::vector<std::byte> packedMap(const std::vector<std::byte>& bytes) {
    const auto packed = mm6r::test::deflate(bytes);
    std::vector<std::byte> entry(8);
    LodBuilder::write32(entry, 0, static_cast<std::uint32_t>(packed.size()));
    LodBuilder::write32(entry, 4, static_cast<std::uint32_t>(bytes.size()));
    entry.insert(entry.end(), packed.begin(), packed.end());
    return entry;
}

// One-sector map with a floor triangle textured "Bark" and no doors.
void writeMaps(const TempDir& dir) {
    mm6r::data::BlvMap map;
    map.vertices = {{0, 0, 0}, {512, 0, 0}, {0, 512, 0}};
    mm6r::data::BlvFace floor;
    floor.sector = 1;
    floor.vertices = {0, 1, 2};
    floor.xDisplacements = floor.yDisplacements = floor.zDisplacements = {0, 0, 0};
    floor.textureU = floor.textureV = {0, 0, 0};
    floor.texture = "Bark";
    map.faces = {floor};
    map.faceExtras.resize(1);
    map.sectors.resize(2);
    mm6r::data::DlvMap state;
    state.chests.resize(1);
    mm6r::data::OdmMap outdoor;
    outdoor.sky = "wtrtyl";
    outdoor.decorations.resize(2);
    dir.write("Data/games.lod", LodBuilder("GameMMVI", "Maps for MMVI.")
                                    .directory("maps")
                                    .entry("d01.blv", packedMap(mm6r::test::writeBlv(map)))
                                    .entry("d01.dlv", packedMap(mm6r::test::writeDlv(state)))
                                    .entry("outa1.odm", packedMap(mm6r::test::writeOdm(outdoor)))
                                    .entry("outa1.ddm", packedMap(mm6r::test::writeDdm(mm6r::data::DdmMap{})))
                                    .build());
}

// A game folder with three textures, two icons, a sprite and dsft.bin;
// archive names in mixed letter case as in the original (one directory:
// on a case-sensitive file system "DATA" and "data" would be two).
void writeGame(const TempDir& dir) {
    dir.write("Data/BITMAPS.LOD", LodBuilder("MMVI", "Bitmaps for MMVI.")
                                      .directory("bitmaps")
                                      .entry("wtrtyl", image("wtrtyl", 4, 4, 1))
                                      .entry("pal001", palette("pal001", {0, 0, 255, 0}))
                                      .entry("Bark", image("Bark", 8, 4, 2))
                                      .entry("pal002", palette("pal002", {255, 0, 0, 0}))
                                      .entry("cobble", image("cobble", 2, 2, 3))
                                      .build());
    dir.write("Data/icons.lod",
              LodBuilder("MMVI", "Icons for MMVI.")
                  .directory("icons")
                  .entry("quit", image("quit", 3, 2, 4))
                  .entry("dsft.bin", frameTable())
                  .entry("dtft.bin", textureFrameTable())
                  .entry("dtile.bin", tableEntry("dtile.bin", mm6r::test::tileTable({"", "Bark"})))
                  .entry("ddeclist.bin",
                         tableEntry("ddeclist.bin",
                                    mm6r::test::decorationList({{.name = "Lamp", .spriteFrame = 0}})))
                  .entry("dmonlist.bin",
                         tableEntry("dmonlist.bin",
                                    mm6r::test::monsterList({{.name = "GoblinA", .standing = "gobsta"}})))
                  .entry("Class.txt", LodBuilder::fileEntry("Class.txt", 4, 0))
                  .entry("BtnNew", image("BtnNew", 5, 1, 5))
                  .build());
    dir.write("Data/Sprites.lod", LodBuilder("MMVI", "Sprites for MMVI.")
                                      .directory("sprites08")
                                      .entry("gob", LodBuilder::spriteEntry("gob", 2, {{0, 1}, {0, 1}}, 1))
                                      .build());
    writeMaps(dir);
}

} // namespace

TEST_CASE("AssetCatalog keeps the images made where it is told, never in the game's folder") {
    const TempDir dir;
    writeGame(dir);
    const auto none = AssetCatalog::open(dir.path());
    REQUIRE(none.ok());
    CHECK(none.value().made().directory().empty());
    const TempDir program;
    const auto kept = AssetCatalog::open(dir.path(), program.path() / "mm6r-ui");
    REQUIRE(kept.ok());
    CHECK(kept.value().made().directory().parent_path() == program.path() / "mm6r-ui");
}

TEST_CASE("AssetCatalog lists textures, icons, sprites and animations") {
    const TempDir dir;
    writeGame(dir);
    const auto catalog = AssetCatalog::open(dir.path());
    if (!catalog) {
        FAIL(catalog.error().message, " ", catalog.error().context);
    }

    const auto textures = catalog.value().names(Kind::Texture);
    REQUIRE(textures.size() == 3);
    CHECK(textures[0] == "Bark");
    CHECK(textures[1] == "cobble");
    CHECK(textures[2] == "wtrtyl");

    const auto icons = catalog.value().names(Kind::Icon);
    REQUIRE(icons.size() == 2);
    CHECK(icons[0] == "BtnNew");
    CHECK(icons[1] == "quit");

    const auto sprites = catalog.value().names(Kind::Sprite);
    REQUIRE(sprites.size() == 1);
    CHECK(sprites[0] == "gob");
    CHECK(catalog.value().hasSprite("GOB"));
    CHECK_FALSE(catalog.value().hasSprite("gob0"));

    const auto animations = catalog.value().animations();
    REQUIRE(animations.size() == 1);
    const auto group = catalog.value().frames().group(animations[0]);
    REQUIRE(group.size() == 2);
    CHECK(group[0].group == "gobsta");

    CHECK(catalog.value().decorations().find("lamp") != nullptr);
    REQUIRE(catalog.value().monsters().byId(1) != nullptr);
    CHECK(catalog.value().monsters().byId(1)->sprite(mm6r::data::MonsterPose::Standing) == "gobsta");

    const auto& textureFrames = catalog.value().textureFrames();
    REQUIRE(textureFrames.findAnimation("WTRTYL").has_value());
    const auto water = textureFrames.animation(*textureFrames.findAnimation("wtrtyl"));
    REQUIRE(water.size() == 2);
    CHECK(water[1].texture == "Bark");
}

TEST_CASE("AssetCatalog decodes images and colours sprites by palette") {
    const TempDir dir;
    writeGame(dir);
    const auto catalog = AssetCatalog::open(dir.path());
    REQUIRE(catalog.ok());

    const auto bark = catalog.value().image(Kind::Texture, "bark");
    REQUIRE(bark.ok());
    CHECK(bark.value().width == 8);
    CHECK(bark.value().levels[0][0] == 2);
    CHECK(catalog.value().image(Kind::Icon, "BtnNew").ok());
    CHECK_FALSE(catalog.value().image(Kind::Icon, "missing").ok());

    // Row 1 of the sprite holds index 10.
    const auto own = catalog.value().sprite("gob");
    REQUIRE(own.ok());
    CHECK(own.value().at(0, 1) == Rgba8{0, 0, 255, 255});
    const auto recoloured = catalog.value().sprite("gob", 2);
    REQUIRE(recoloured.ok());
    CHECK(recoloured.value().at(0, 1) == Rgba8{255, 0, 0, 255});
    CHECK_FALSE(catalog.value().sprite("gob", 9).ok());
    CHECK_FALSE(catalog.value().sprite("nosuch").ok());
}

TEST_CASE("AssetCatalog finds a picture GrayFace's patch adds where icons.lod has none") {
    const TempDir dir;
    writeGame(dir);
    {
        const auto catalog = AssetCatalog::open(dir.path());
        REQUIRE(catalog.ok());
        CHECK_FALSE(catalog.value().icon("GF-ASpell").ok());
    }
    dir.write("Data/00 add.icons.lod", LodBuilder("MMVI", "Icons for MMVI.")
                                           .directory("icons")
                                           .entry("GF-ASpell", image("GF-ASpell", 6, 2, 4))
                                           .entry("BtnNew", image("BtnNew", 7, 1, 1))
                                           .build());
    const auto catalog = AssetCatalog::open(dir.path());
    REQUIRE(catalog.ok());
    const auto added = catalog.value().icon("GF-ASpell");
    REQUIRE(added.ok());
    CHECK(added.value().width() == 6);
    // icons.lod's own picture comes first.
    CHECK(catalog.value().icon("BtnNew").value().width() == 5);
}

TEST_CASE("AssetCatalog lists indoor maps and loads geometry with state") {
    const TempDir dir;
    writeGame(dir);
    const auto catalog = AssetCatalog::open(dir.path());
    REQUIRE(catalog.ok());

    const auto maps = catalog.value().indoorMaps();
    REQUIRE(maps.size() == 1);
    CHECK(maps[0] == "d01");

    const auto map = catalog.value().indoorMap("D01");
    if (!map) {
        FAIL(map.error().message, " ", map.error().context);
    }
    CHECK(map.value().geometry.faces.size() == 1);
    CHECK(map.value().geometry.faces[0].texture == "Bark");
    CHECK(map.value().state.chests.size() == 1);
    CHECK_FALSE(catalog.value().indoorMap("d02").ok());
}

TEST_CASE("AssetCatalog lists outdoor maps and loads them with state and tiles") {
    const TempDir dir;
    writeGame(dir);
    const auto catalog = AssetCatalog::open(dir.path());
    REQUIRE(catalog.ok());
    const auto maps = catalog.value().outdoorMaps();
    REQUIRE(maps.size() == 1);
    CHECK(maps[0] == "outa1");
    const auto map = catalog.value().outdoorMap("OUTA1");
    if (!map) {
        FAIL(map.error().message, " ", map.error().context);
    }
    CHECK(map.value().geometry.sky == "wtrtyl");
    CHECK(map.value().geometry.decorations.size() == 2);
    CHECK(catalog.value().tiles().entries().size() == 2);
    CHECK(catalog.value().tiles().entries()[1].texture == "Bark");
}

TEST_CASE("AssetCatalog gives every mip level of a texture") {
    const TempDir dir;
    writeGame(dir);
    const auto catalog = AssetCatalog::open(dir.path());
    REQUIRE(catalog.ok());
    const auto levels = catalog.value().textureLevels("bark");
    REQUIRE(levels.size() == 1); // the fixture textures have one level
    CHECK(levels[0].width() == 8);
    CHECK(levels[0].height() == 4);
    CHECK(catalog.value().textureLevels("missing").empty());
}

TEST_CASE("AssetCatalog fails without the archives") {
    const TempDir dir;
    CHECK_FALSE(AssetCatalog::open(dir.path()).ok());
}

TEST_CASE("assets: AssetCatalog names every map of games.lod" * doctest::skip(!mm6r::test::hasData())) {
    const auto catalog = AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto& stats = catalog.value().mapStats();
    CHECK_FALSE(stats.maps().empty());
    for (const auto& map : catalog.value().outdoorMaps()) {
        CHECK_MESSAGE(stats.nameOf(map + ".odm").has_value(), map);
    }
    CHECK(stats.nameOf("d01.blv").has_value());
}

TEST_CASE("assets: AssetCatalog gives the icons, fonts and videos a house shows" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    const auto portrait = catalog.value().icon("npc385");
    REQUIRE(portrait.ok());
    CHECK(portrait.value().width() > 40);
    const auto font = catalog.value().font("ARRUS.FNT");
    REQUIRE(font.ok());
    CHECK(font.value().height() == 19);
    const auto video = catalog.value().video("STABLES");
    REQUIRE(video.ok());
    CHECK(video.value().size() > 1000);
    CHECK_FALSE(catalog.value().video("nothing").ok());
}

TEST_CASE("assets: AssetCatalog gives every picture of ui/paper_doll.json" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    std::ifstream in(std::filesystem::path(MM6R_UI_DIR) / "paper_doll.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto doll = mm6r::ui::parsePaperDoll(text, "paper_doll.json");
    REQUIRE(doll.ok());
    const auto& d = doll.value();
    std::vector<std::string> names = {d.cloakOther, d.offHand, d.hand, d.magnifier, d.ringBack, d.ringClose};
    for (const auto* posed : {&d.bodies, &d.armor}) {
        for (const auto& p : *posed) {
            names.insert(names.end(), {p.body, p.arm1, p.arm2});
        }
    }
    for (const auto* pictures : {&d.helms, &d.belts, &d.cloaks}) {
        for (const auto& [number, name] : *pictures) {
            names.push_back(name);
        }
    }
    for (const auto& name : names) {
        CAPTURE(name);
        CHECK(catalog.value().icon(name).ok());
    }
}

TEST_CASE("assets: AssetCatalog gives what the screens before the game show" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto catalog = mm6r::assets::AssetCatalog::open(*mm6r::test::dataPath());
    REQUIRE(catalog.ok());
    // The story of the segue: parts of text, each ended by a zero.
    const auto story = catalog.value().iconFile("intro.str");
    REQUIRE(story.ok());
    CHECK(story.value().size() > 500);
    CHECK(std::ranges::count(story.value(), std::byte{0}) > 3);
    CHECK(catalog.value().icon("title.pcx").ok());
    CHECK(catalog.value().icon("segue_bg.pcx").ok());
    CHECK(catalog.value().icon("start06d").ok());
    CHECK(catalog.value().font("quick.fnt").ok());
    // The loading screen's.
    for (const char* picture :
         {"loading.pcx", "womover.pcx", "womover2.pcx", "demover.pcx", "demover2.pcx"}) {
        CHECK(catalog.value().icon(picture).ok());
    }
    const auto ball = catalog.value().icon("fireball", true);
    REQUIRE(ball.ok());
    CHECK(ball.value().width() < 64);
    for (const char* video : {"3dologo", "jvc", "MM6Intro", "credits"}) {
        const auto bytes = catalog.value().video(video);
        REQUIRE(bytes.ok());
        const auto played = mm6r::assets::SmackerVideo::open(bytes.value());
        REQUIRE(played.ok());
        CHECK(played.value().frameCount() > 10);
        CHECK(played.value().frameSeconds() > 0.0);
    }
}
