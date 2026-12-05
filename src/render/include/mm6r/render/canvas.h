#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/texture.h"

#include <memory>
#include <span>

namespace mm6r::render {

// The 2D layer of the interface (06-ui-overlay.md): textured and filled
// rectangles in pixels from the top left, drawn over the world and under the
// debug UI, blended by their alpha, in the order they are given; glass that
// sees the world through it. Needs a live
// Renderer for its whole life; draws between Renderer::beginFrame and endFrame.
class Canvas {
public:
    // A rectangle of a texture: where it goes and which part of the texture.
    struct Quad {
        Vec2 position{0.0f}; // top left, pixels
        Vec2 size{0.0f};
        Vec2 uvMin{0.0f};
        Vec2 uvMax{1.0f};
    };

    static core::Result<std::unique_ptr<Canvas>> create();
    ~Canvas();

    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    // Starts the layer of this frame over a frame of `size` pixels.
    void begin(IVec2 size, IVec2 origin = IVec2(0));

    // Draws `quads` of `texture` tinted by `rgba` (0xRRGGBBAA: white keeps
    // its colours).
    void draw(const Texture& texture, std::span<const Quad> quads, u32 rgba = 0xFFFFFFFF);
    // Fills a rectangle with `rgba`.
    void fill(Vec2 position, Vec2 size, u32 rgba);
    // A stone of coloured glass `rgba` (its alpha unused) in `quad`, its flat
    // facets from the map `facets` (rg: the x and y of each pixel's facet
    // normal, y down, 0.5 for flat; b: the lines of the facets' edges; a:
    // the stone's cover): each facet shows the world under the stone bent by
    // its slope (refraction) and tinted by its colour; the facets turned to
    // the light (from the top left) catch it, the slanted ones reflect more
    // (Fresnel), the edges on the light's side are bright, on the other
    // dark. Sees the world only, not the interface drawn before it.
    void glass(const Texture& facets, const Quad& quad, u32 rgba);

private:
    struct State;
    explicit Canvas(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
