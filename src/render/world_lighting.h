#pragma once

// Internal: the lighting uniforms of the world shader (shaders/world).

#include "mm6r/assets/outdoor_lighting.h"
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
          m_haze(bgfx::createUniform("u_haze", bgfx::UniformType::Vec4)),
          m_hazeEdge(bgfx::createUniform("u_hazeEdge", bgfx::UniformType::Vec4)) {}
    ~LightingUniforms() {
        bgfx::destroy(m_hazeEdge);
        bgfx::destroy(m_haze);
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
        }
        const std::array<float, 4> parameters{static_cast<float>(count), lighting.enabled ? 1.0f : 0.0f,
                                              assets::kFullDarknessDepth, lighting.uniformDarkness};
        bgfx::setUniform(m_lighting, parameters.data());
        const std::array<float, 4> haze{lighting.haze.r, lighting.haze.g, lighting.haze.b, lighting.haze.a};
        bgfx::setUniform(m_haze, haze.data());
        bgfx::setUniform(m_hazeEdge, kHazeEdge.data());
        if (count > 0) {
            bgfx::setUniform(m_lights, positions.data(), static_cast<u16>(count));
            bgfx::setUniform(m_brightness, brightness.data(), static_cast<u16>(count));
        }
    }

private:
    // x: the edge of an outdoor map, y: the width of the haze within it.
    static constexpr std::array<float, 4> kHazeEdge{assets::kMapEdge, assets::kHazeWidth, 0.0f, 0.0f};

    bgfx::UniformHandle m_lighting;
    bgfx::UniformHandle m_lights;
    bgfx::UniformHandle m_brightness;
    bgfx::UniformHandle m_haze;
    bgfx::UniformHandle m_hazeEdge;
};

} // namespace mm6r::render
