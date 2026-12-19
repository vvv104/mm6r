#include "mm6r/assets/art_pack.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <numbers>

#include "support/temp_dir.h"

TEST_CASE("ArtPack: the decorations' models of its manifest, by name in any case") {
    const auto pack = mm6r::assets::ArtPack::parse(
        R"({"name": "test", "entries": {
              "decor/Shp": {"model": "models/decor/shp/model.glb", "yaw": 90, "height": 600},
              "decor/tree07": {"model": "models/decor/tree07/model.glb"},
              "tex/wtrtyl": {"albedo": "textures/wtrtyl.png"}}})",
        "pack");
    REQUIRE(pack.ok());
    const auto* ship = pack.value().decoration("SHP");
    REQUIRE(ship != nullptr);
    CHECK(ship->file == std::filesystem::path("pack") / "models/decor/shp/model.glb");
    CHECK(ship->yaw == doctest::Approx(std::numbers::pi / 2.0));
    CHECK(ship->height == 600.0f);
    const auto* tree = pack.value().decoration("tree07");
    REQUIRE(tree != nullptr);
    CHECK(tree->yaw == 0.0f);
    CHECK_FALSE(tree->height.has_value());
    CHECK(pack.value().decoration("wtrtyl") == nullptr);
    CHECK(pack.value().sprite("shp2") == nullptr);
    CHECK_FALSE(pack.value().empty());
    CHECK_FALSE(mm6r::assets::ArtPack::parse("[1, 2]", "pack").ok());
}

TEST_CASE("ArtPack: the pictures standing for sprites, by name in any case") {
    const auto pack = mm6r::assets::ArtPack::parse(
        R"({"entries": {"sprite/SHP2": {"picture": "sprites/shp2.png"}, "sprite/shp3": {}}})", "pack");
    REQUIRE(pack.ok());
    const auto* side = pack.value().sprite("shp2");
    REQUIRE(side != nullptr);
    CHECK(*side == std::filesystem::path("pack") / "sprites/shp2.png");
    CHECK(pack.value().sprite("shp3") == nullptr);
    CHECK(pack.value().decoration("shp2") == nullptr);
    CHECK_FALSE(pack.value().empty());
}

TEST_CASE("ArtPack: none where no manifest is") {
    const mm6r::test::TempDir dir;
    const auto none = mm6r::assets::ArtPack::open(dir.path());
    REQUIRE(none.ok());
    CHECK(none.value().empty());
    {
        std::ofstream out(dir.path() / "manifest.json");
        out << R"({"entries": {"decor/shp": {"model": "ship.glb"}}})";
    }
    const auto one = mm6r::assets::ArtPack::open(dir.path());
    REQUIRE(one.ok());
    CHECK(one.value().decoration("shp") != nullptr);
}
