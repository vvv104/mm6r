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
          m_fog(bgfx::createUniform("u_fog", bgfx::UniformType::Vec4)),
          m_fogEdge(bgfx::createUniform("u_fogEdge", bgfx::UniformType::Vec4)),
          m_mist(bgfx::createUniform("u_mist", bgfx::UniformType::Vec4)),
          m_mistRange(bgfx::createUniform("u_mistRange", bgfx::UniformType::Vec4)),
          m_daylight(bgfx::createUniform("u_daylight", bgfx::UniformType::Vec4)),
          m_direct(bgfx::createUniform("u_direct", bgfx::UniformType::Vec4)),
          m_ambient(bgfx::createUniform("u_ambient", bgfx::UniformType::Vec4)),
          m_reach(bgfx::createUniform("u_reach", bgfx::UniformType::Vec4)),
          m_reachWave(bgfx::createUniform("u_reachWave", bgfx::UniformType::Vec4)) {}
    ~LightingUniforms() {
        bgfx::destroy(m_reachWave);
        bgfx::destroy(m_reach);
        bgfx::destroy(m_ambient);
        bgfx::destroy(m_direct);
        bgfx::destroy(m_daylight);
        bgfx::destroy(m_mistRange);
        bgfx::destroy(m_mist);
        bgfx::destroy(m_fogEdge);
        bgfx::destroy(m_fog);
        bgfx::destroy(m_brightness);
        bgfx::destroy(m_lights);
        bgfx::destroy(m_lighting);
    }
    LightingUniforms(const LightingUniforms&) = delete;
    LightingUniforms& operator=(const LightingUniforms&) = delete;

    // For the next draw call; disabled draws as the texture is.
    void set(const IndoorLighting& lighting) const {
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
        if (count > 0) {
            bgfx::setUniform(m_lights, positions.data(), static_cast<u16>(count));
            bgfx::setUniform(m_brightness, brightness.data(), static_cast<u16>(count));
        }
    }

private:
    bgfx::UniformHandle m_lighting;
    bgfx::UniformHandle m_lights;
    bgfx::UniformHandle m_brightness;
    bgfx::UniformHandle m_fog;
    bgfx::UniformHandle m_fogEdge;
    bgfx::UniformHandle m_mist;
    bgfx::UniformHandle m_mistRange;
    bgfx::UniformHandle m_daylight;
    bgfx::UniformHandle m_direct;
    bgfx::UniformHandle m_ambient;
    bgfx::UniformHandle m_reach;
    bgfx::UniformHandle m_reachWave;
};

} // namespace mm6r::render
