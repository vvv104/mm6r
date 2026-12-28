#pragma once

// Internal: the lighting uniforms of the world shader (shaders/world).

#include "mm6r/render/indoor_scene.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <array>

namespace mm6r::render {

// Handles of the lighting uniforms. bgfx shares a uniform by name, so every
// owner holds a reference of its own.
class LightingUniforms {
public:
    LightingUniforms()
        : m_lighting(bgfx::createUniform("u_lighting", bgfx::UniformType::Vec4)),
          m_lights(bgfx::createUniform("u_lights", bgfx::UniformType::Vec4, static_cast<u16>(kMaxLights))),
          m_brightness(bgfx::createUniform("u_lightBrightness", bgfx::UniformType::Vec4,
                                           static_cast<u16>(kMaxLights))),
          m_fireLights(
              bgfx::createUniform("u_fireLights", bgfx::UniformType::Vec4, static_cast<u16>(kMaxFireLights))),
          m_fireColours(bgfx::createUniform("u_fireColours", bgfx::UniformType::Vec4,
                                            static_cast<u16>(kMaxFireLights))),
          m_fireCount(bgfx::createUniform("u_fireCount", bgfx::UniformType::Vec4)),
          m_fireShadow(bgfx::createUniform("u_fireShadow", bgfx::UniformType::Vec4)),
          m_fireShadowMatrices(bgfx::createUniform("u_fireShadowMtx", bgfx::UniformType::Mat4,
                                                   static_cast<u16>(kShadowedFires * kFireShadowSides))),
          m_firePoint(bgfx::createUniform("u_firePoint", bgfx::UniformType::Vec4)),
          m_fireShadowSampler(bgfx::createUniform("s_fireShadow", bgfx::UniformType::Sampler)),
          m_fog(bgfx::createUniform("u_fog", bgfx::UniformType::Vec4)),
          m_fogEdge(bgfx::createUniform("u_fogEdge", bgfx::UniformType::Vec4)),
          m_mist(bgfx::createUniform("u_mist", bgfx::UniformType::Vec4)),
          m_mistRange(bgfx::createUniform("u_mistRange", bgfx::UniformType::Vec4)),
          m_daylight(bgfx::createUniform("u_daylight", bgfx::UniformType::Vec4)),
          m_direct(bgfx::createUniform("u_direct", bgfx::UniformType::Vec4)),
          m_ambient(bgfx::createUniform("u_ambient", bgfx::UniformType::Vec4)),
          m_reach(bgfx::createUniform("u_reach", bgfx::UniformType::Vec4)),
          m_reachWave(bgfx::createUniform("u_reachWave", bgfx::UniformType::Vec4)),
          m_shadow(bgfx::createUniform("u_shadow", bgfx::UniformType::Vec4)),
          m_shadowTexel(bgfx::createUniform("u_shadowTexel", bgfx::UniformType::Vec4)),
          m_shadowMatrices(
              bgfx::createUniform("u_shadowMtx", bgfx::UniformType::Mat4, static_cast<u16>(kShadowCascades))),
          m_shadowPoint(bgfx::createUniform("u_shadowPoint", bgfx::UniformType::Vec4)),
          m_shade(bgfx::createUniform("u_shade", bgfx::UniformType::Vec4)),
          m_cloudPlane(bgfx::createUniform("u_skyPlane", bgfx::UniformType::Vec4)),
          m_clouds(bgfx::createUniform("u_clouds", bgfx::UniformType::Vec4)),
          m_sun(bgfx::createUniform("u_sun", bgfx::UniformType::Vec4)),
          m_moon(bgfx::createUniform("u_moon", bgfx::UniformType::Vec4)),
          m_moonLight(bgfx::createUniform("u_moonLight", bgfx::UniformType::Vec4)),
          m_stars(bgfx::createUniform("u_stars", bgfx::UniformType::Vec4, 3)),
          m_eye(bgfx::createUniform("u_eye", bgfx::UniformType::Vec4)),
          m_water(bgfx::createUniform("u_water", bgfx::UniformType::Vec4)),
          m_waterColour(bgfx::createUniform("u_waterColour", bgfx::UniformType::Vec4)),
          m_waves(bgfx::createUniform("u_waves", bgfx::UniformType::Vec4)),
          m_waveTurns(bgfx::createUniform("u_waveTurns", bgfx::UniformType::Vec4)),
          m_splashes(
              bgfx::createUniform("u_splashes", bgfx::UniformType::Vec4, static_cast<u16>(kMaxSplashes))),
          m_drops(bgfx::createUniform("u_drops", bgfx::UniformType::Vec4, static_cast<u16>(kMaxDrops))),
          m_waveSampler(bgfx::createUniform("s_waves", bgfx::UniformType::Sampler)),
          m_clip(bgfx::createUniform("u_clip", bgfx::UniformType::Vec4)),
          m_reflect(bgfx::createUniform("u_reflect", bgfx::UniformType::Vec4)),
          m_reflectionSampler(bgfx::createUniform("s_reflection", bgfx::UniformType::Sampler)),
          m_shore(bgfx::createUniform("u_shore", bgfx::UniformType::Vec4)),
          m_shoreSampler(bgfx::createUniform("s_shore", bgfx::UniformType::Sampler)),
          m_shadowSamplers{bgfx::createUniform("s_shadow0", bgfx::UniformType::Sampler),
                           bgfx::createUniform("s_shadow1", bgfx::UniformType::Sampler),
                           bgfx::createUniform("s_shadow2", bgfx::UniformType::Sampler),
                           bgfx::createUniform("s_shadow3", bgfx::UniformType::Sampler)} {}
    ~LightingUniforms() {
        for (const auto sampler : m_shadowSamplers) {
            bgfx::destroy(sampler);
        }
        bgfx::destroy(m_shoreSampler);
        bgfx::destroy(m_shore);
        bgfx::destroy(m_reflectionSampler);
        bgfx::destroy(m_reflect);
        bgfx::destroy(m_clip);
        bgfx::destroy(m_waveSampler);
        bgfx::destroy(m_drops);
        bgfx::destroy(m_splashes);
        bgfx::destroy(m_waveTurns);
        bgfx::destroy(m_waves);
        bgfx::destroy(m_waterColour);
        bgfx::destroy(m_water);
        bgfx::destroy(m_eye);
        bgfx::destroy(m_stars);
        bgfx::destroy(m_moonLight);
        bgfx::destroy(m_moon);
        bgfx::destroy(m_sun);
        bgfx::destroy(m_clouds);
        bgfx::destroy(m_cloudPlane);
        bgfx::destroy(m_shade);
        bgfx::destroy(m_shadowPoint);
        bgfx::destroy(m_shadowMatrices);
        bgfx::destroy(m_shadowTexel);
        bgfx::destroy(m_shadow);
        bgfx::destroy(m_reachWave);
        bgfx::destroy(m_reach);
        bgfx::destroy(m_ambient);
        bgfx::destroy(m_direct);
        bgfx::destroy(m_daylight);
        bgfx::destroy(m_mistRange);
        bgfx::destroy(m_mist);
        bgfx::destroy(m_fogEdge);
        bgfx::destroy(m_fog);
        bgfx::destroy(m_fireShadowSampler);
        bgfx::destroy(m_firePoint);
        bgfx::destroy(m_fireShadowMatrices);
        bgfx::destroy(m_fireShadow);
        bgfx::destroy(m_fireCount);
        bgfx::destroy(m_fireColours);
        bgfx::destroy(m_fireLights);
        bgfx::destroy(m_brightness);
        bgfx::destroy(m_lights);
        bgfx::destroy(m_lighting);
    }
    LightingUniforms(const LightingUniforms&) = delete;
    LightingUniforms& operator=(const LightingUniforms&) = delete;

    // For the next draw call; disabled draws as the texture is. `water`: the
    // faces are water, under our own light drawn with waves mirroring the sky;
    // `terrain`: the ground, the waves washing onto its shores; `falling`: a
    // sprite whose marked pixels are a fountain's falling water, drawn as
    // water under the sky (the sun on). Water indoors (IndoorLighting::
    // stillWater) lies still, rings spreading on it from drops.
    void set(const IndoorLighting& lighting, bool water = false, bool terrain = false,
             bool falling = false) const {
        const std::size_t count = lighting.enabled ? std::min(lighting.lights.size(), kMaxLights) : 0;
        std::array<float, 4 * kMaxLights> positions{};
        std::array<float, 4 * kMaxLights> brightness{};
        for (std::size_t i = 0; i < count; ++i) {
            const auto& light = lighting.lights[i];
            positions[(4 * i) + 0] = light.position.x;
            positions[(4 * i) + 1] = light.position.y;
            positions[(4 * i) + 2] = light.position.z;
            positions[(4 * i) + 3] = light.radius;
            brightness[4 * i] = std::max(light.brightness, 0.0f);
            brightness[(4 * i) + 1] = light.listed ? static_cast<float>(light.sector) + 1.0f : 0.0f;
        }
        const std::array<float, 4> parameters{static_cast<float>(count), lighting.enabled ? 1.0f : 0.0f,
                                              assets::kFullDarknessDepth * lighting.reach,
                                              lighting.uniformDarkness};
        bgfx::setUniform(m_lighting, parameters.data());
        const bool sprite = lighting.firePoint.w > 0.0f;
        const std::size_t fires =
            lighting.enabled || sprite ? std::min(lighting.fires.size(), kMaxFireLights) : 0;
        std::array<float, 4 * kMaxFireLights> firePlaces{};
        std::array<float, 4 * kMaxFireLights> fireColours{};
        for (std::size_t i = 0; i < fires; ++i) {
            const auto& fire = lighting.fires[i];
            firePlaces[(4 * i) + 0] = fire.position.x;
            firePlaces[(4 * i) + 1] = fire.position.y;
            firePlaces[(4 * i) + 2] = fire.position.z;
            firePlaces[(4 * i) + 3] = fire.radius;
            fireColours[(4 * i) + 0] = fire.colour.x;
            fireColours[(4 * i) + 1] = fire.colour.y;
            fireColours[(4 * i) + 2] = fire.colour.z;
        }
        const std::array<float, 4> fireCount{static_cast<float>(fires), 0.0f, 0.0f, 0.0f};
        bgfx::setUniform(m_fireCount, fireCount.data());
        if (fires > 0) {
            bgfx::setUniform(m_fireLights, firePlaces.data(), static_cast<u16>(kMaxFireLights));
            bgfx::setUniform(m_fireColours, fireColours.data(), static_cast<u16>(kMaxFireLights));
        }
        const auto& fireShadows = lighting.fireShadows;
        const std::size_t shadowed =
            fireShadows.texture != 0xFFFF ? std::min({fireShadows.count, fires, kShadowedFires}) : 0;
        const std::array<float, 4> fireShadow{static_cast<float>(shadowed), fireShadows.texelShare, 0.0f,
                                              0.0f};
        bgfx::setUniform(m_fireShadow, fireShadow.data());
        const std::array<float, 4> firePoint{lighting.firePoint.x, lighting.firePoint.y, lighting.firePoint.z,
                                             lighting.firePoint.w};
        bgfx::setUniform(m_firePoint, firePoint.data());
        if (shadowed > 0) {
            bgfx::setUniform(m_fireShadowMatrices, fireShadows.lookup.data(),
                             static_cast<u16>(kShadowedFires * kFireShadowSides));
            bgfx::setTexture(kFireShadowStage, m_fireShadowSampler, bgfx::TextureHandle{fireShadows.texture});
        }
        const std::array<float, 4> fog{lighting.fog.r, lighting.fog.g, lighting.fog.b, lighting.fog.a};
        const std::array<float, 4> fogEdge{lighting.fogEdge.x, lighting.fogEdge.y, 0.0f, 0.0f};
        bgfx::setUniform(m_fog, fog.data());
        bgfx::setUniform(m_fogEdge, fogEdge.data());
        const std::array<float, 4> mist{lighting.mist.r, lighting.mist.g, lighting.mist.b, lighting.mist.a};
        const std::array<float, 4> mistRange{lighting.mistRange.x, lighting.mistRange.y, 0.0f, 0.0f};
        bgfx::setUniform(m_mist, mist.data());
        bgfx::setUniform(m_mistRange, mistRange.data());
        const auto& sun = lighting.daylight;
        const std::array<float, 4> daylight{sun.direction.x, sun.direction.y, sun.direction.z,
                                            sun.on && lighting.enabled ? 1.0f : 0.0f};
        const std::array<float, 4> direct{sun.direct.x, sun.direct.y, sun.direct.z, 0.0f};
        const std::array<float, 4> ambient{sun.ambient.x, sun.ambient.y, sun.ambient.z, 0.0f};
        bgfx::setUniform(m_daylight, daylight.data());
        bgfx::setUniform(m_direct, direct.data());
        bgfx::setUniform(m_ambient, ambient.data());
        const std::array<float, 4> reach{lighting.reachSphere.x, lighting.reachSphere.y,
                                         lighting.reachSphere.z, lighting.reachSphere.w};
        bgfx::setUniform(m_reach, reach.data());
        const std::array<float, 4> wave{lighting.reachSeconds, 0.0f, 0.0f, 0.0f};
        bgfx::setUniform(m_reachWave, wave.data());
        const auto& shadows = lighting.shadows;
        const bool shaded = shadows.on && sun.on;
        const bool clouded = sun.on && lighting.cloudPlane.x > 0.0f;
        const std::array<float, 4> shadow{shaded ? 1.0f : 0.0f, shadows.texelShare, clouded ? 1.0f : 0.0f,
                                          0.0f};
        bgfx::setUniform(m_shadow, shadow.data());
        const std::array<float, 4> point{lighting.shadowPoint.x, lighting.shadowPoint.y,
                                         lighting.shadowPoint.z, sun.on ? lighting.shadowPoint.w : 0.0f};
        // The clouds always, for the ground's wetness in them (z) is seen
        // without the sun too.
        const auto& clouds = lighting.clouds;
        const std::array<float, 4> cloudValues{clouds.x, clouds.y, sun.on ? clouds.z : 0.0f, clouds.w};
        bgfx::setUniform(m_clouds, cloudValues.data());
        if (clouded) {
            const auto& plane = lighting.cloudPlane;
            const std::array<float, 4> planeValues{plane.x, plane.y, plane.z, plane.w};
            bgfx::setUniform(m_cloudPlane, planeValues.data());
        }
        bgfx::setUniform(m_shadowPoint, point.data());
        const std::array<float, 4> shade{lighting.shade.r, lighting.shade.g, lighting.shade.b, 1.0f};
        bgfx::setUniform(m_shade, shade.data());
        if (shaded) {
            static_assert(kShadowCascades == 4);
            const std::array<float, 4> texel{shadows.texel[0], shadows.texel[1], shadows.texel[2],
                                             shadows.texel[3]};
            bgfx::setUniform(m_shadowTexel, texel.data());
            bgfx::setUniform(m_shadowMatrices, shadows.lookup.data(), static_cast<u16>(kShadowCascades));
            for (std::size_t i = 0; i < kShadowCascades; ++i) {
                bgfx::setTexture(static_cast<u8>(kFirstShadowStage + i), m_shadowSamplers[i],
                                 bgfx::TextureHandle{shadows.textures[i]});
            }
        }
        const bool waves = water && lighting.enabled && sun.on;
        const Vec2 wind = lighting.sky.wind;
        const bool fountain = falling && sun.on;
        const bool still = water && lighting.enabled && lighting.stillWater;
        const std::array<float, 4> waterValues{waves ? 1.0f : (fountain ? 2.0f : (still ? 3.0f : 0.0f)),
                                               lighting.waterSeconds, wind.x, wind.y};
        bgfx::setUniform(m_water, waterValues.data());
        const std::array<float, 4> clip{lighting.clip.x, lighting.clip.y, 0.0f, 0.0f};
        bgfx::setUniform(m_clip, clip.data());
        const auto& mirror = lighting.reflection;
        const bool mirrored = (waves || still) && mirror.x > 0.5f && lighting.reflectionTexture != 0xFFFF;
        const std::array<float, 4> reflect{mirrored ? 1.0f : 0.0f, mirror.y, mirror.z, mirror.w};
        bgfx::setUniform(m_reflect, reflect.data());
        if (mirrored) {
            bgfx::setTexture(kReflectionStage, m_reflectionSampler,
                             bgfx::TextureHandle{lighting.reflectionTexture});
        }
        const auto& by = lighting.shore;
        const bool washed = terrain && lighting.enabled && sun.on;
        const bool shored = (waves || washed) && by.x > 0.5f && lighting.shoreTexture != 0xFFFF;
        const std::array<float, 4> shore{shored ? 1.0f : 0.0f, by.y, by.z, washed ? 1.0f : 0.0f};
        bgfx::setUniform(m_shore, shore.data());
        if (shored) {
            bgfx::setTexture(kShoreStage, m_shoreSampler, bgfx::TextureHandle{lighting.shoreTexture});
        }
        if (waves || fountain) {
            const auto& sky = lighting.sky;
            const std::array<float, 4> towardsSun{sky.sun.x, sky.sun.y, sky.sun.z, 0.0f};
            const std::array<float, 4> moon{sky.moon.x, sky.moon.y, sky.moon.z, sky.moonLit};
            const std::array<float, 4> moonLight{sky.moonLight.x, sky.moonLight.y, sky.moonLight.z, 0.0f};
            const std::array<float, 12> stars{sky.stars[0].x, sky.stars[0].y, sky.stars[0].z, 0.0f,
                                              sky.stars[1].x, sky.stars[1].y, sky.stars[1].z, 0.0f,
                                              sky.stars[2].x, sky.stars[2].y, sky.stars[2].z, 0.0f};
            const std::array<float, 4> eye{lighting.eye.x, lighting.eye.y, lighting.eye.z, 1.0f};
            bgfx::setUniform(m_sun, towardsSun.data());
            bgfx::setUniform(m_moon, moon.data());
            bgfx::setUniform(m_moonLight, moonLight.data());
            bgfx::setUniform(m_stars, stars.data(), 3);
            bgfx::setUniform(m_eye, eye.data());
            const auto& look = lighting.waves;
            const std::array<float, 4> waveLook{look.x, look.y, look.z, look.w};
            bgfx::setUniform(m_waves, waveLook.data());
            bgfx::setUniform(m_splashes, lighting.splashes.data(), static_cast<u16>(kMaxSplashes));
            const auto& turns = lighting.waveTurns;
            const std::array<float, 4> waveTurns{turns.x, turns.y, turns.z, turns.w};
            bgfx::setUniform(m_waveTurns, waveTurns.data());
            if (lighting.waveTexture != 0xFFFF) {
                bgfx::setTexture(kWaveStage, m_waveSampler, bgfx::TextureHandle{lighting.waveTexture});
            }
        }
        if (still && !waves && !fountain) {
            const std::array<float, 4> eye{lighting.eye.x, lighting.eye.y, lighting.eye.z, 1.0f};
            bgfx::setUniform(m_eye, eye.data());
            bgfx::setUniform(m_drops, lighting.drops.data(), static_cast<u16>(kMaxDrops));
        }
        if (waves || washed || fountain) {
            const auto& own = lighting.waterColour;
            const std::array<float, 4> waterColour{own.r, own.g, own.b, 0.0f};
            bgfx::setUniform(m_waterColour, waterColour.data());
        }
        if (count > 0) {
            bgfx::setUniform(m_lights, positions.data(), static_cast<u16>(count));
            bgfx::setUniform(m_brightness, brightness.data(), static_cast<u16>(count));
        }
    }

private:
    bgfx::UniformHandle m_lighting;
    bgfx::UniformHandle m_lights;
    bgfx::UniformHandle m_brightness;
    bgfx::UniformHandle m_fireLights;
    bgfx::UniformHandle m_fireColours;
    bgfx::UniformHandle m_fireCount;
    bgfx::UniformHandle m_fireShadow;
    bgfx::UniformHandle m_fireShadowMatrices;
    bgfx::UniformHandle m_firePoint;
    bgfx::UniformHandle m_fireShadowSampler;
    bgfx::UniformHandle m_fog;
    bgfx::UniformHandle m_fogEdge;
    bgfx::UniformHandle m_mist;
    bgfx::UniformHandle m_mistRange;
    bgfx::UniformHandle m_daylight;
    bgfx::UniformHandle m_direct;
    bgfx::UniformHandle m_ambient;
    bgfx::UniformHandle m_reach;
    bgfx::UniformHandle m_reachWave;
    bgfx::UniformHandle m_shadow;
    bgfx::UniformHandle m_shadowTexel;
    bgfx::UniformHandle m_shadowMatrices;
    bgfx::UniformHandle m_shadowPoint;
    bgfx::UniformHandle m_shade;
    bgfx::UniformHandle m_cloudPlane;
    bgfx::UniformHandle m_clouds;
    bgfx::UniformHandle m_sun;
    bgfx::UniformHandle m_moon;
    bgfx::UniformHandle m_moonLight;
    bgfx::UniformHandle m_stars;
    bgfx::UniformHandle m_eye;
    bgfx::UniformHandle m_water;
    bgfx::UniformHandle m_waterColour;
    bgfx::UniformHandle m_waves;
    bgfx::UniformHandle m_waveTurns;
    bgfx::UniformHandle m_splashes;
    bgfx::UniformHandle m_drops;
    bgfx::UniformHandle m_waveSampler;
    bgfx::UniformHandle m_clip;
    bgfx::UniformHandle m_reflect;
    bgfx::UniformHandle m_reflectionSampler;
    bgfx::UniformHandle m_shore;
    bgfx::UniformHandle m_shoreSampler;
    std::array<bgfx::UniformHandle, kShadowCascades> m_shadowSamplers;
    // The texture stages of the shadows (fs_world.sc); 0 is the face's.
    static constexpr std::size_t kFirstShadowStage = 1;
    // The stage of the mirrored world's picture (fs_world.sc).
    static constexpr u8 kReflectionStage = 5;
    // The stage of the water's distance from the land (fs_world.sc).
    static constexpr u8 kShoreStage = 6;
    // The stage of the water's waves (water.sh).
    static constexpr u8 kWaveStage = 7;
    // The fires' shadows (FireShadows).
    static constexpr u8 kFireShadowStage = 11;
};

} // namespace mm6r::render
