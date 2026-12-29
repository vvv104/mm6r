#include "mm6r/tools/mm6tool.h"

#include <doctest/doctest.h>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "support/lod_builder.h"
#include "support/temp_dir.h"

using mm6r::test::LodBuilder;
using mm6r::test::TempDir;
namespace tools = mm6r::tools;

namespace {

struct Output {
    int code = 0;
    std::string out;
    std::string err;
};

Output runTool(std::vector<std::string> args) {
    const std::vector<std::string_view> views(args.begin(), args.end());
    std::ostringstream out;
    std::ostringstream err;
    const int code = tools::run(views, out, err);
    return {.code = code, .out = out.str(), .err = err.str()};
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void writeArchive(const TempDir& dir) {
    dir.write("icons.lod", LodBuilder("MMVI", "test")
                               .directory("icons")
                               .entry("Class.txt", "table")
                               .entry("dsft.bin", "xy")
                               .build());
}

} // namespace

TEST_CASE("mm6tool without a command prints usage") {
    const auto result = runTool({});
    CHECK(result.code == tools::kExitUsage);
    CHECK(result.err.find("usage") != std::string::npos);
    CHECK(runTool({"bogus"}).code == tools::kExitUsage);
    CHECK(runTool({"list"}).code == tools::kExitUsage);
}

TEST_CASE("mm6tool fire-cut takes a row number and a game's folder") {
    const TempDir dir;
    const auto bad = runTool({"fire-cut", dir.path().string(), "brzier00", "12x", "out.png"});
    CHECK(bad.code == tools::kExitUsage);
    CHECK(bad.err.find("<top>") != std::string::npos);
    const auto noGame = runTool({"fire-cut", dir.path().string(), "brzier00", "121", "out.png"});
    CHECK(noGame.code == tools::kExitFailure);
    CHECK(runTool({"fire-cut", dir.path().string()}).code == tools::kExitUsage);
}

TEST_CASE("mm6tool list prints every entry") {
    TempDir dir;
    writeArchive(dir);
    const auto result = runTool({"list", (dir.path() / "icons.lod").string()});
    CHECK(result.code == tools::kExitOk);
    CHECK(result.out.find("Class.txt") != std::string::npos);
    CHECK(result.out.find("dsft.bin") != std::string::npos);
    CHECK(result.out.find("2 entries") != std::string::npos);
}

TEST_CASE("mm6tool list reports a missing archive") {
    TempDir dir;
    const auto result = runTool({"list", (dir.path() / "missing.lod").string()});
    CHECK(result.code == tools::kExitFailure);
    CHECK(result.err.find("missing.lod") != std::string::npos);
}

TEST_CASE("mm6tool extract writes each entry as stored") {
    TempDir dir;
    writeArchive(dir);
    const auto outDir = dir.path() / "out";
    const auto result = runTool({"extract", (dir.path() / "icons.lod").string(), outDir.string()});
    CHECK(result.code == tools::kExitOk);
    CHECK(readFile(outDir / "Class.txt") == "table");
    CHECK(readFile(outDir / "dsft.bin") == "xy");
}

TEST_CASE("mm6tool unpack writes the files of a save ready to open") {
    TempDir dir;
    dir.write("save.mm6", LodBuilder("MMVI", "")
                              .directory("chapter")
                              .entry("header.bin", "first")
                              .entry("header.bin", "second")
                              .entry("bad.dlv", "no map")
                              .build());
    const auto outDir = dir.path() / "out";
    const auto result = runTool({"unpack", (dir.path() / "save.mm6").string(), outDir.string()});
    CHECK(result.code == tools::kExitFailure); // of the bad one, the rest is there
    CHECK(result.err.find("bad.dlv") != std::string::npos);
    CHECK(result.out.starts_with("2 of 3 files"));
    CHECK(readFile(outDir / "header.bin") == "first");
    CHECK(readFile(outDir / "header (2).bin") == "second");
}

TEST_CASE("mm6tool inventory describes every archive of a game directory") {
    TempDir dir;
    dir.write("game/data/icons.lod", LodBuilder("MMVI", "Icons")
                                         .directory("icons")
                                         .entry("Footer", LodBuilder::imageEntry("Footer", 4, 2, 5))
                                         .entry("Class.txt", LodBuilder::fileEntry("Class.txt", 3, 0))
                                         .build());
    dir.write("game/data/games.lod", LodBuilder("GameMMVI", "Maps")
                                         .directory("maps")
                                         .entry("d01.blv", LodBuilder::mapEntry(2, 40))
                                         .build());
    dir.write("game/data/notes.txt", "not an archive");
    const auto outDir = dir.path() / "out";

    const auto result = runTool({"inventory", (dir.path() / "game").string(), outDir.string()});
    CHECK(result.code == tools::kExitOk);

    const auto json = nlohmann::json::parse(readFile(outDir / "inventory.json"));
    REQUIRE(json["archives"].size() == 2);
    REQUIRE(json["entries"].size() == 3);
    CHECK(json["summary"]["image"] == 1);
    CHECK(json["summary"]["text-table"] == 1);
    CHECK(json["summary"]["map"] == 1);

    bool foundFooter = false;
    for (const auto& entry : json["entries"]) {
        if (entry["name"] == "Footer") {
            foundFooter = true;
            CHECK(entry["archive"] == "icons.lod");
            CHECK(entry["kind"] == "image");
            CHECK(entry["width"] == 4);
            CHECK(entry["height"] == 2);
            CHECK(entry["key"] == "ui/footer");
        }
    }
    CHECK(foundFooter);

    const std::string csv = readFile(outDir / "inventory.csv");
    CHECK(csv.starts_with("archive,name,kind,stored_size,unpacked_size,width,height,key\n"));
    CHECK(csv.find("games.lod,d01.blv,map,") != std::string::npos);
}

TEST_CASE("mm6tool inventory fails without a data directory") {
    TempDir dir;
    const auto result = runTool({"inventory", dir.path().string(), (dir.path() / "out").string()});
    CHECK(result.code == tools::kExitFailure);
}

TEST_CASE("mm6tool extract --png converts images and keeps other entries raw") {
    TempDir dir;
    // Stored (unpacked size 0) 4x2 image: 8 index bytes and a palette.
    auto image = LodBuilder::headerEntry("Footer", 8, 8, 4, 2, 0, 8 + 768);
    dir.write(
        "icons.lod",
        LodBuilder("MMVI", "").directory("icons").entry("Footer", image).entry("Class.txt", "table").build());
    const auto outDir = dir.path() / "out";
    const auto result = runTool({"extract", "--png", (dir.path() / "icons.lod").string(), outDir.string()});
    CHECK(result.code == tools::kExitOk);
    CHECK(readFile(outDir / "Footer.png").starts_with("\x89PNG"));
    CHECK_FALSE(std::filesystem::exists(outDir / "Footer"));
    CHECK(readFile(outDir / "Class.txt") == "table");
}

TEST_CASE("mm6tool extract --png colours sprites with palettes from bitmaps.lod") {
    TempDir dir;
    dir.write("data/sprites.lod",
              LodBuilder("MMVI", "")
                  .directory("sprites08")
                  .entry("goblin", LodBuilder::spriteEntry("goblin", 3, {{.begin = 0, .end = 2}}, 4))
                  .build());
    dir.write("data/BITMAPS.LOD", LodBuilder("MMVI", "")
                                      .directory("bitmaps")
                                      .entry("pal004", LodBuilder::paletteEntry("pal004"))
                                      .build());
    const auto outDir = dir.path() / "out";
    const auto result =
        runTool({"extract", "--png", (dir.path() / "data" / "sprites.lod").string(), outDir.string()});
    CHECK(result.code == tools::kExitOk);
    CHECK(readFile(outDir / "goblin.png").starts_with("\x89PNG"));
}

TEST_CASE("mm6tool extract --png fails on sprites without bitmaps.lod") {
    TempDir dir;
    dir.write("sprites.lod",
              LodBuilder("MMVI", "")
                  .directory("sprites08")
                  .entry("goblin", LodBuilder::spriteEntry("goblin", 3, {{.begin = 0, .end = 2}}, 4))
                  .build());
    const auto result =
        runTool({"extract", "--png", (dir.path() / "sprites.lod").string(), (dir.path() / "out").string()});
    CHECK(result.code == tools::kExitFailure);
    CHECK(result.err.find("bitmaps.lod") != std::string::npos);
}

TEST_CASE("mm6tool extract refuses entry names that leave the directory") {
    TempDir dir;
    dir.write("bad.lod", LodBuilder("MMVI", "").directory("icons").entry("../evil.txt", "x").build());
    const auto result =
        runTool({"extract", (dir.path() / "bad.lod").string(), (dir.path() / "out").string()});
    CHECK(result.code == tools::kExitFailure);
    CHECK_FALSE(std::filesystem::exists(dir.path() / "evil.txt"));
}
