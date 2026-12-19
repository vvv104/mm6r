#include "mm6r/assets/model.h"
#include "mm6r/core/png.h"

#include <doctest/doctest.h>
#include <glm/geometric.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <numbers>
#include <string>
#include <vector>

namespace {

void put(std::vector<std::byte>& out, const void* data, std::size_t size) {
    const auto* bytes = static_cast<const std::byte*>(data);
    out.insert(out.end(), bytes, bytes + size);
}

void putU32(std::vector<std::byte>& out, std::uint32_t value) {
    put(out, &value, sizeof value);
}

void pad(std::vector<std::byte>& out, std::byte with) {
    while (out.size() % 4 != 0) {
        out.push_back(with);
    }
}

// A .glb of one triangle in glTF's y up: (0,0,0), (2,0,0), (0,4,-1), with
// uvs and a 2×1 red and blue picture, its node moved 1 along x.
std::vector<std::byte> triangleGlb() {
    mm6r::core::Image picture(2, 1);
    picture.at(0, 0) = {.r = 255, .g = 0, .b = 0, .a = 255};
    picture.at(1, 0) = {.r = 0, .g = 0, .b = 255, .a = 255};
    const auto png = mm6r::core::encodePng(picture);

    std::vector<std::byte> bin;
    const float positions[] = {0, 0, 0, 2, 0, 0, 0, 4, -1};
    const float normals[] = {0, 0, 1, 0, 0, 1, 0, 0, 1};
    const float uvs[] = {0, 0, 1, 0, 0, 1};
    const std::uint16_t indices[] = {0, 1, 2, 0};
    put(bin, positions, sizeof positions);
    put(bin, normals, sizeof normals);
    put(bin, uvs, sizeof uvs);
    put(bin, indices, sizeof indices);
    const auto pngAt = bin.size();
    put(bin, png.data(), png.size());
    pad(bin, std::byte{0});

    const std::string json =
        R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],)"
        R"("nodes":[{"mesh":0,"translation":[1,0,0]}],)"
        R"("meshes":[{"primitives":[{"attributes":{"POSITION":0,"NORMAL":1,"TEXCOORD_0":2},"indices":3,"material":0}]}],)"
        R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],)"
        R"("textures":[{"source":0}],"images":[{"bufferView":4,"mimeType":"image/png"}],)"
        R"("accessors":[)"
        R"({"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,-1],"max":[2,4,0]},)"
        R"({"bufferView":1,"componentType":5126,"count":3,"type":"VEC3"},)"
        R"({"bufferView":2,"componentType":5126,"count":3,"type":"VEC2"},)"
        R"({"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"}],)"
        R"("bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":36},)"
        R"({"buffer":0,"byteOffset":72,"byteLength":24},{"buffer":0,"byteOffset":96,"byteLength":6},)"
        R"({"buffer":0,"byteOffset":)" +
        std::to_string(pngAt) + R"(,"byteLength":)" + std::to_string(png.size()) + R"(}],)" +
        R"("buffers":[{"byteLength":)" + std::to_string(bin.size()) + R"(}]})";
    std::vector<std::byte> chunk;
    put(chunk, json.data(), json.size());
    pad(chunk, std::byte{' '});

    std::vector<std::byte> glb;
    putU32(glb, 0x46546C67U); // "glTF"
    putU32(glb, 2);
    putU32(glb, static_cast<std::uint32_t>(12 + 8 + chunk.size() + 8 + bin.size()));
    putU32(glb, static_cast<std::uint32_t>(chunk.size()));
    putU32(glb, 0x4E4F534AU); // "JSON"
    glb.insert(glb.end(), chunk.begin(), chunk.end());
    putU32(glb, static_cast<std::uint32_t>(bin.size()));
    putU32(glb, 0x004E4942U); // "BIN"
    glb.insert(glb.end(), bin.begin(), bin.end());
    return glb;
}

} // namespace

TEST_CASE("model: a .glb read, turned to z up, its picture with it") {
    const auto model = mm6r::assets::parseGlb(triangleGlb(), "triangle.glb");
    REQUIRE(model.ok());
    REQUIRE(model.value().parts.size() == 1);
    const auto& part = model.value().parts[0];
    REQUIRE(part.positions.size() == 3);
    CHECK(part.indices == std::vector<mm6r::u32>{0, 1, 2});
    // glTF's (x, y, z) is the map's (x, -z, y); the node's move applied.
    CHECK(part.positions[0] == mm6r::Vec3(1.0f, 0.0f, 0.0f));
    CHECK(part.positions[1] == mm6r::Vec3(3.0f, 0.0f, 0.0f));
    CHECK(part.positions[2] == mm6r::Vec3(1.0f, 1.0f, 4.0f));
    CHECK(part.normals[0] == mm6r::Vec3(0.0f, -1.0f, 0.0f));
    CHECK(part.uvs[2] == mm6r::Vec2(0.0f, 1.0f));
    REQUIRE(part.picture.width() == 2);
    CHECK(part.picture.at(1, 0).b == 255);
    CHECK(model.value().low == mm6r::Vec3(1.0f, 0.0f, 0.0f));
    CHECK(model.value().high == mm6r::Vec3(3.0f, 1.0f, 4.0f));
    // Not a .glb.
    const std::vector<std::byte> junk(64, std::byte{7});
    CHECK_FALSE(mm6r::assets::parseGlb(junk, "junk.glb").ok());
}

TEST_CASE("model: placed as world batches, scaled to a height, turned, its bottom middle at a point") {
    const auto model = mm6r::assets::parseGlb(triangleGlb(), "triangle.glb").value();
    // Twice as tall (4 to 8), turned a quarter (x to y), at (100, 200, 50).
    const auto placed = mm6r::assets::placeModel(model, "art:ship", mm6r::Vec3(100.0f, 200.0f, 50.0f),
                                                 std::numbers::pi_v<float> / 2.0f, 8.0f);
    REQUIRE(placed.batches.size() == 1);
    REQUIRE(placed.pictures.size() == 1);
    const auto& batch = placed.batches[0];
    CHECK(batch.texture == "art:ship#0");
    REQUIRE(batch.vertices.size() == 3);
    CHECK(batch.indices.size() == 3);
    // Drawn as the world's faces: its outline, all in one range of sector 0.
    CHECK(batch.lines.size() == 6);
    REQUIRE(batch.sectors.size() == 1);
    CHECK(batch.sectors[0].sector == 0);
    CHECK(batch.sectors[0].indexCount == 3);
    CHECK(batch.sectors[0].lineCount == 6);
    // The box's bottom middle, (2, 0.5, 0), goes to the point: the first
    // corner, (1, 0, 0), is 1 back along x and 0.5 back along y from it,
    // doubled and turned: (1, -2, 0) from the point.
    const auto& first = batch.vertices[0];
    CHECK(first.x == doctest::Approx(101.0f));
    CHECK(first.y == doctest::Approx(198.0f));
    CHECK(first.z == doctest::Approx(50.0f));
    CHECK(batch.vertices[2].z == doctest::Approx(58.0f));
    // The normal turned with it, still of length 1; not kept to a range.
    CHECK(first.nx == doctest::Approx(1.0f));
    CHECK(first.ny == doctest::Approx(0.0f));
    CHECK(first.uMin > first.uMax);
    CHECK(placed.pictures[0].width() == 2);
}
