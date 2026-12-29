#include "mm6r/render/frame_data.h"

#include <doctest/doctest.h>

#include <array>

using mm6r::Vec3;
using mm6r::Vec4;
using mm6r::render::frameData;
using mm6r::render::FrameData;
using mm6r::render::IndoorLighting;

namespace {

Vec4 texel(const FrameData& data, std::size_t at) {
    return {data.at(4 * at), data.at((4 * at) + 1), data.at((4 * at) + 2), data.at((4 * at) + 3)};
}

} // namespace

TEST_CASE("render: frameData puts each array of the frame where frame_data.sh reads it") {
    const std::array<mm6r::assets::PointLight, 2> lights{{
        {.position = Vec3(1.0f, 2.0f, 3.0f),
         .radius = 400.0f,
         .brightness = 20.0f,
         .sector = 7,
         .listed = true},
        {.position = Vec3(-5.0f, 6.0f, -7.0f),
         .radius = 100.0f,
         .brightness = -3.0f,
         .sector = 2,
         .listed = false},
    }};
    const std::array<mm6r::assets::FireLight, 1> fires{{
        {.position = Vec3(10.0f, 20.0f, 30.0f), .radius = 600.0f, .colour = Vec3(0.9f, 0.5f, 0.2f)},
    }};
    IndoorLighting lighting{.enabled = true, .lights = lights, .fires = fires};
    lighting.drops.at(3) = Vec4(11.0f, 12.0f, 0.5f, 0.8f);
    lighting.shadows.lookup.at(2) = glm::mat4(1.0f);
    lighting.shadows.lookup.at(2)[1] = glm::vec4(21.0f, 22.0f, 23.0f, 24.0f);

    const auto data = frameData(lighting);
    REQUIRE(data.has_value());
    CHECK(texel(*data, mm6r::render::kFrameLightsAt + 0) == Vec4(1.0f, 2.0f, 3.0f, 400.0f));
    CHECK(texel(*data, mm6r::render::kFrameLightsAt + 1) == Vec4(-5.0f, 6.0f, -7.0f, 100.0f));
    // A light of a sector's list gives its sector counted from 1; a
    // darkening one lights nothing.
    CHECK(texel(*data, mm6r::render::kFrameBrightnessAt + 0) == Vec4(20.0f, 8.0f, 0.0f, 0.0f));
    CHECK(texel(*data, mm6r::render::kFrameBrightnessAt + 1) == Vec4(0.0f, 0.0f, 0.0f, 0.0f));
    CHECK(texel(*data, mm6r::render::kFrameFireLightsAt) == Vec4(10.0f, 20.0f, 30.0f, 600.0f));
    CHECK(texel(*data, mm6r::render::kFrameFireColoursAt) == Vec4(0.9f, 0.5f, 0.2f, 0.0f));
    CHECK(texel(*data, mm6r::render::kFrameDropsAt + 3) == Vec4(11.0f, 12.0f, 0.5f, 0.8f));
    // The third matrix's second column.
    CHECK(texel(*data, mm6r::render::kFrameShadowsAt + 9) == Vec4(21.0f, 22.0f, 23.0f, 24.0f));
    // Its first column, of the identity it was.
    CHECK(texel(*data, mm6r::render::kFrameShadowsAt + 8) == Vec4(1.0f, 0.0f, 0.0f, 0.0f));
}

TEST_CASE("render: frameData gives the same texels for draws of one frame lit alike") {
    const std::array<mm6r::assets::PointLight, 1> lights{{{.position = Vec3(1.0f), .radius = 50.0f}}};
    const IndoorLighting faces{.enabled = true, .lights = lights};
    IndoorLighting mirrored = faces;
    mirrored.clip = mm6r::Vec2(1.0f, -100.0f);
    IndoorLighting sprite = faces;
    sprite.firePoint = Vec4(1.0f, 2.0f, 3.0f, 40.0f);
    CHECK(frameData(faces) == frameData(mirrored));
    CHECK(frameData(faces) == frameData(sprite));
}

TEST_CASE("render: frameData leaves the frame's texels to an unlit draw") {
    // The outlines are drawn unlit, with no lights: their draws must not
    // put empty texels over the frame's.
    CHECK_FALSE(frameData(IndoorLighting{.enabled = false, .lights = {}}).has_value());
    // A sprite takes its fires' light unlit too.
    CHECK(frameData(IndoorLighting{.enabled = false, .lights = {}, .firePoint = Vec4(0.0f, 0.0f, 0.0f, 1.0f)})
              .has_value());
}

TEST_CASE("render: frameData's places are the numbers of frame_data.sh") {
    // The shader cannot include the header: the same numbers stand there.
    CHECK(mm6r::render::kFrameLightsAt == 0);
    CHECK(mm6r::render::kFrameBrightnessAt == 32);
    CHECK(mm6r::render::kFrameFireLightsAt == 64);
    CHECK(mm6r::render::kFrameFireColoursAt == 80);
    CHECK(mm6r::render::kFrameDropsAt == 96);
    CHECK(mm6r::render::kFrameShadowsAt == 128);
    CHECK(mm6r::render::kFrameDataTexels == 144);
}
