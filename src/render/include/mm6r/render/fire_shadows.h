#pragma once

#include "mm6r/assets/fire_light.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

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
// shader's frameFireLight w, worked out alike).
[[nodiscard]] inline float fireShadowReach(float radius) {
    return radius > 12.0f ? radius : 12.0f;
}

// The angle each side of a fire's cube sees: a little more than its 90
// degrees, 8 pixels more at each edge, so that a point near where two sides
// meet lies on the one whose way is nearest and its samples round it stay in
// that side's square instead of reaching into the next one's (which drew thin
// dark lines through the fire along those meetings).
[[nodiscard]] float fireShadowSideAngle();

// Where in the atlas a point lies that fire `fire` sees at `seen` (the point
// less the fire's place): the side of its cube (+x, -x, +y, -y, +z, -z: that
// of its largest coordinate, x before y before z) and its place in atlas
// coordinates, the rows from the top, or from the bottom where `fromBottom`
// (OpenGL). The world shader works it out alike (fireSquare), from the fire's
// place, without a matrix of each side: those took 6 KB of every draw's
// uniforms, past what bgfx's Vulkan keeps for a frame's draws (05-rendering.md).
struct FireShadowPlace {
    std::size_t side = 0;
    Vec2 at{0.0f};
};
[[nodiscard]] FireShadowPlace fireShadowPlace(std::size_t fire, Vec3 seen, bool fromBottom);

// What the world shader needs of the fires' shadows of a frame: how many
// fires; a texel of a side in atlas coordinates; how far a side sees (1 over
// the tangent of half its angle); whether the atlas's rows run from the
// bottom; the atlas.
struct FireShadowLook {
    std::size_t count = 0;
    float texelShare = 0.0f;
    float focal = 0.0f;
    bool fromBottom = false;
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
