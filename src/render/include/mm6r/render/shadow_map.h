#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/shadow_cascades.h"

#include <glm/mat4x4.hpp>

#include <array>
#include <cstddef>
#include <memory>

namespace mm6r::render {

// What the world shader needs of the shadows of a frame: for each square of
// shadowCascades, the way from the world to its depth texture (the texture's
// coordinates and depth), the size of its texel in map units and the
// texture; off, nothing is in shadow.
struct ShadowLook {
    bool on = false;
    std::array<glm::mat4, kShadowCascades> lookup{};
    std::array<float, kShadowCascades> texel{};
    std::array<u16, kShadowCascades> textures{};
    float texelShare = 0.0f; // a texel in texture coordinates
};

// The depth textures of the shadows and the views that draw them, one a
// square, before the world (05-rendering.md). Needs a live Renderer for its
// whole life; create fails where the GPU cannot compare depths in a shader.
class ShadowMap {
public:
    static constexpr int kResolution = 2048;

    static core::Result<std::unique_ptr<ShadowMap>> create();
    ~ShadowMap();

    ShadowMap(const ShadowMap&) = delete;
    ShadowMap& operator=(const ShadowMap&) = delete;

    // Between Renderer::beginFrame and the world: clears the squares and
    // sets the light's view of each.
    void begin(const std::array<ShadowCascade, kShadowCascades>& cascades);
    // Draws the vertex and index buffers set (positions and texture
    // coordinates as assets::WorldVertex) into square `cascade`: their depth
    // where `texture` shows.
    void submit(std::size_t cascade, u16 texture) const;
    // The squares of the last begin, for the world shader.
    [[nodiscard]] ShadowLook look() const;
    // Whether the depth runs -1..1 (OpenGL), for shadowCascades.
    [[nodiscard]] static bool homogeneousDepth();

private:
    struct State;

    explicit ShadowMap(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
