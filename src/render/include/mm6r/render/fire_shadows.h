#pragma once

#include "mm6r/assets/fire_light.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <glm/mat4x4.hpp>

#include <array>
#include <cstddef>
#include <memory>
#include <span>

namespace mm6r::render {

// How many of our fires' lights cast shadows at once (all those a frame
// lights with, IndoorLighting::fires), and the six sides each sees round it.
inline constexpr std::size_t kShadowedFires = 16;
inline constexpr std::size_t kFireShadowSides = 6;

// How far a fire's shadows reach for a light reaching `radius`: what the
// atlas keeps is the distance from the fire as a share of it (the world
// shader's u_fireLights w, worked out alike).
[[nodiscard]] inline float fireShadowReach(float radius) {
    return radius > 12.0f ? radius : 12.0f;
}

// What the world shader needs of the fires' shadows of a frame: for each
// shadowed fire and side (+x, -x, +y, -y, +z, -z), the way from the world to
// the depth atlas (its coordinates and depth); how many fires; a texel of a
// side in atlas coordinates; the atlas.
struct FireShadowLook {
    std::size_t count = 0;
    std::array<glm::mat4, kShadowedFires * kFireShadowSides> lookup{};
    float texelShare = 0.0f;
    u16 texture = 0xFFFF;
};

// The distance of what stands round our fires, seen from each anew every
// frame, the same in every side of its cube (no seam where two meet), into
// one atlas of kShadowedFires rows of kFireShadowSides squares,
// before the world (05-rendering.md). Needs a live Renderer for its whole
// life; create fails where the GPU cannot compare depths in a shader.
class FireShadows {
public:
    static constexpr int kSide = 512; // pixels of a side

    static core::Result<std::unique_ptr<FireShadows>> create();
    ~FireShadows();

    FireShadows(const FireShadows&) = delete;
    FireShadows& operator=(const FireShadows&) = delete;

    // Between Renderer::beginFrame and the world: clears the atlas and sets
    // the views of the first kShadowedFires of `lights`, each out to its
    // radius.
    void begin(std::span<const assets::FireLight> lights);
    // How many fires the last begin set.
    [[nodiscard]] std::size_t count() const;
    // Where fire `fire` of the last begin stands and how far it reaches.
    [[nodiscard]] const assets::FireLight& light(std::size_t fire) const;
    // Draws the vertex and index buffers set (as ShadowMap::submit) into
    // side `side` of fire `fire`: their depth where `texture` shows.
    void submit(std::size_t fire, std::size_t side, u16 texture) const;
    // The last begin's, for the world shader.
    [[nodiscard]] FireShadowLook look() const;

private:
    struct State;

    explicit FireShadows(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
