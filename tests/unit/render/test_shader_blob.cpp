#include "mm6r/render/shader_blob.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

using mm6r::render::findShader;
using mm6r::render::fireShadowDrawUniformBytes;
using mm6r::render::uniformBytes;
using mm6r::render::worldDrawUniformBytes;
using mm6r::shaders::Blob;

namespace {

// Vulkan's shaders (SPIR-V) are built where Vulkan is drawn with: not on
// macOS, whose builds hold Metal's alone (cmake/shaders.cmake).
#if defined(__APPLE__)
constexpr bool kNoSpirv = true;
#else
constexpr bool kNoSpirv = false;
#endif

} // namespace

TEST_CASE("render: findShader picks the variant of a profile") {
    static constexpr std::array<std::uint8_t, 3> kDx{1, 2, 3};
    static constexpr std::array<std::uint8_t, 2> kSpirv{4, 5};
    static const Blob kTable[] = {
        {"dx11", kDx.data(), static_cast<std::uint32_t>(kDx.size())},
        {"spirv", kSpirv.data(), static_cast<std::uint32_t>(kSpirv.size())},
        {nullptr, nullptr, 0},
    };

    const auto spirv = findShader(kTable, "spirv");
    REQUIRE(spirv.size() == 2);
    CHECK(spirv[0] == 4);
    CHECK(findShader(kTable, "dx11").size() == 3);
    CHECK(findShader(kTable, "metal").empty());
}

namespace {

// A shader as bgfx's shaderc writes it (version 11): its kind, two hashes,
// its uniforms (one: name, type, count, register, registers, the texture's
// kind, dimension and format), its code and a zero, its attributes (one) and
// the bytes of its uniforms.
std::vector<std::uint8_t> madeShader(std::uint16_t bytes) {
    std::vector<std::uint8_t> out{'F', 'S', 'H', 11, 1, 2, 3, 4, 5, 6, 7, 8, 1, 0};
    out.push_back(7);
    out.insert(out.end(), {'u', '_', 'l', 'i', 'g', 'h', 't'});
    out.insert(out.end(), {0x12, 1, 0, 0, 32, 0, 0, 0, 0, 0});
    out.insert(out.end(), {3, 0, 0, 0, 0xAA, 0xBB, 0xCC, 0});
    out.insert(out.end(), {1, 9, 0});
    out.push_back(static_cast<std::uint8_t>(bytes & 0xFFU));
    out.push_back(static_cast<std::uint8_t>(bytes >> 8U));
    return out;
}

} // namespace

TEST_CASE("render: uniformBytes reads the bytes of a shader's uniforms") {
    const auto shader = madeShader(512);
    CHECK(uniformBytes(shader) == 512);
    // Cut short anywhere: nothing.
    for (std::size_t length = 0; length + 1 < shader.size(); ++length) {
        CAPTURE(length);
        CHECK_FALSE(uniformBytes(std::span(shader).first(length)).has_value());
    }
    // Not a shader of bgfx's: nothing.
    auto other = shader;
    other[0] = 'X';
    CHECK_FALSE(uniformBytes(other).has_value());
}

TEST_CASE("render: the draws of a frame keep within what bgfx's Vulkan holds of their uniforms" *
          doctest::skip(kNoSpirv)) {
    // bgfx 1.129's Vulkan keeps 128 bytes of uniforms for each of its 65535
    // draws of a frame, in one buffer it does not check (renderer_vk.cpp), and
    // writes each draw's uniforms of both shaders there, each at a multiple of
    // the card's alignment (at most 256). The fires' matrices of each side,
    // 6 KB of each draw, crashed it outdoors at under 900 draws (New Sorpigal
    // at night drew 1463 times, F12); the frame's arrays of lights, 3.3 KB of
    // each, in a dungeon, at over 2500 (frame_data.h holds them now); there
    // too, as a fireball flew, the casters of the fires' shadows, drawn into
    // up to 96 sides, with bgfx's array of 32 model matrices, 2 KB of each.
    // 4096 draws of the world and 8000 of the casters keep room over that.
    constexpr std::size_t kFrameBytes = std::size_t{128} * 65535;
    constexpr std::size_t kWorldDraws = 4096;
    constexpr std::size_t kCasterDraws = 8000;
    const auto world = worldDrawUniformBytes("spirv");
    const auto caster = fireShadowDrawUniformBytes("spirv");
    REQUIRE(world.has_value());
    REQUIRE(caster.has_value());
    CHECK((*world * kWorldDraws) + (*caster * kCasterDraws) <= kFrameBytes);
}
