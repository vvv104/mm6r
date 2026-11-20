#include "mm6r/core/vfs.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <string>
#include <vector>

#include "support/temp_dir.h"

using mm6r::core::Vfs;
using mm6r::test::TempDir;

namespace {

std::string asString(const std::vector<std::byte>& bytes) {
    std::string text;
    text.reserve(bytes.size());
    for (const std::byte b : bytes) {
        text.push_back(static_cast<char>(b));
    }
    return text;
}

} // namespace

TEST_CASE("Vfs reads files case-insensitively") {
    TempDir dir;
    dir.write("Data/Games.LOD", "archive");

    Vfs vfs;
    REQUIRE(vfs.mountDirectory(dir.path()).ok());

    CHECK(vfs.exists("data/games.lod"));
    CHECK(vfs.exists("DATA/GAMES.lod"));
    const auto bytes = vfs.readFile("data/games.lod");
    REQUIRE(bytes.ok());
    CHECK(asString(bytes.value()) == "archive");
}

TEST_CASE("Vfs prefers the directory mounted last") {
    TempDir base;
    TempDir overlay;
    base.write("icons.lod", "base");
    base.write("only-base.txt", "kept");
    overlay.write("ICONS.LOD", "overlay");

    Vfs vfs;
    REQUIRE(vfs.mountDirectory(base.path()).ok());
    REQUIRE(vfs.mountDirectory(overlay.path()).ok());

    CHECK(asString(vfs.readFile("icons.lod").value()) == "overlay");
    CHECK(asString(vfs.readFile("only-base.txt").value()) == "kept");
}

TEST_CASE("Vfs reports a missing file with its path") {
    TempDir dir;
    Vfs vfs;
    REQUIRE(vfs.mountDirectory(dir.path()).ok());

    CHECK_FALSE(vfs.exists("missing.lod"));
    const auto bytes = vfs.readFile("missing.lod");
    REQUIRE_FALSE(bytes.ok());
    CHECK(bytes.error().context.find("missing.lod") != std::string::npos);
}

TEST_CASE("Vfs rejects a directory that does not exist") {
    TempDir dir;
    Vfs vfs;
    CHECK_FALSE(vfs.mountDirectory(dir.path() / "absent").ok());
}

TEST_CASE("Vfs does not resolve paths outside its roots") {
    TempDir dir;
    dir.write("inner/file.txt", "x");
    Vfs vfs;
    REQUIRE(vfs.mountDirectory(dir.path() / "inner").ok());

    CHECK_FALSE(vfs.resolve("../inner/file.txt").ok());
    CHECK_FALSE(vfs.resolve("/file.txt").ok());
    CHECK_FALSE(vfs.resolve("").ok());
    CHECK(vfs.resolve("./file.txt").ok());
}

TEST_CASE("Vfs does not treat a directory as a file") {
    TempDir dir;
    dir.write("maps/d01.blv", "x");
    Vfs vfs;
    REQUIRE(vfs.mountDirectory(dir.path()).ok());

    CHECK_FALSE(vfs.exists("maps"));
    CHECK(vfs.exists("maps/d01.blv"));
}
