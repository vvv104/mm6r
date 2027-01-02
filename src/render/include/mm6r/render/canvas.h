#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/texture.h"

#include <cstddef>
#include <memory>
#include <span>

namespace mm6r::render {

// The 2D layer of the interface (06-ui-overlay.md): textured and filled
// rectangles in pixels from the top left, drawn over the world and under the
// debug UI, blended by their alpha, in the order they are given; cut stones that
// see the world through them. Needs a live
// Renderer for its whole life; draws between Renderer::beginFrame and endFrame.
class Canvas {
public:
    // A rectangle of a texture: where it goes and which part of the texture.
    struct Quad {
        Vec2 position{0.0f}; // top left, pixels
        Vec2 size{0.0f};
        Vec2 uvMin{0.0f};
        Vec2 uvMax{1.0f};
        bool chinese = false;
    };

    static core::Result<std::unique_ptr<Canvas>> create();
    ~Canvas();

    Canvas(const Canvas&) = delete;
    Canvas& operator=(const Canvas&) = delete;

    // Starts the layer of this frame over a frame of `size` pixels.
    void begin(IVec2 size, IVec2 origin = IVec2(0));

    // Draws `quads` of `texture` tinted by `rgba` (0xRRGGBBAA: white keeps
    // its colours). For a pre-rendered Chinese label, pass the glyph cell
    // height so its shadow matches that of individually drawn characters.
    void draw(const Texture& texture, std::span<const Quad> quads, u32 rgba = 0xFFFFFFFF,
              float shadowCellHeight = 0.0f);

    // Whole screen pixels down and right. A typical 16-18 px cell needs
    // two pixels for the shadow to clear the antialiased stroke.
    [[nodiscard]] static constexpr int textShadowOffset(float cellHeight) {
        const int pixels = static_cast<int>(cellHeight / 10.0f + 0.5f);
        return pixels > 0 ? pixels : 1;
    }

    // Whether Chinese glyphs of the colour `rgba` (0xRRGGBBAA) get the black
    // shadow the Latin glyphs have drawn in: light text over the world does,
    // dark text on parchment does not (a shadow muddies it).
    [[nodiscard]] static constexpr bool shadowsChinese(u32 rgba) {
        const u32 red = (rgba >> 24U) & 0xFFU;
        const u32 green = (rgba >> 16U) & 0xFFU;
        const u32 blue = (rgba >> 8U) & 0xFFU;
        // Rec. 601 luma, weights in thousandths: above half is light.
        return red * 299U + green * 587U + blue * 114U > 128U * 1000U;
    }
    // Fills a rectangle with `rgba`.
    void fill(Vec2 position, Vec2 size, u32 rgba);
    void fill(std::span<const Quad> quads, u32 rgba);
    // A cut stone: a convex solid, the faces it is cut to (xyz an outward
    // normal, w the offset along it; x right, y down, z towards the viewer),
    // `extent` units across the rectangle it is drawn in, centred on it; of
    // a material that takes `absorption` of the light a unit of the way
    // through it, a channel, and bends it by `refraction`; it gives `glow`
    // of light of itself where it is `thickness` thick (less where thinner,
    // up to half as much again where thicker).
    struct Gem {
        std::span<const Vec4> faces; // at most kMaxGemFaces
        Vec2 extent{1.0f};
        Vec3 absorption{0.0f};
        float refraction = 1.5f;
        Vec3 glow{0.0f};
        float thickness = 1.0f;
    };
    static constexpr std::size_t kMaxGemFaces = 32;

    // Draws `gem` in `quad` as light makes it look: each ray from the viewer
    // is reflected off the stone and bent into it, goes from face to face
    // inside, losing light by the way, and partly leaves at each face
    // (Fresnel; held in at the faces past the critical angle); what leaves
    // upwards sees a soft light from the top left, what leaves downwards the
    // world under the stone (not the interface drawn before it).
    void gem(const Gem& gem, const Quad& quad);

    // Water in a glass tube: the light it lets through across the tube's
    // middle, a channel, and its level, a share of the rectangle's height
    // from its top (0: full; above 1: none), and the light it gives itself
    // across the tube's middle.
    struct Liquid {
        Vec3 colour{1.0f};
        float level = 2.0f;
        Vec3 glow{0.0f};
    };

    // Draws a round glass tube in `quad` from its surface map `surface` (rg:
    // the x and y of the tube's normal, y down, 0.5 facing the viewer; a: the
    // share of a pixel the tube covers; ui::ovalTube), `thickness` pixels
    // across, holding `liquid`: the glass reflects a soft light from the top
    // left (Fresnel), the world behind shows through bent as by a lens, and
    // below the level through the water too, tinted and glowing the more the
    // longer the way through it, a light line at its surface.
    void tube(const Texture& surface, const Quad& quad, float thickness, const Liquid& liquid);

    // Draws a watch glass over the round face inscribed in `quad`: a dome
    // whose side stands upright at its edge and rounds over smoothly into a
    // flat top, `height` of its radius high, the larger `roundness` (2 and
    // more) the nearer the edge it rounds; clear, reflecting a soft light
    // from the top left (Fresnel) over what is drawn under it.
    void dome(const Quad& quad, float height = 0.35f, float roundness = 4.0f);

    // Draws a flat piece of sheet metal painted glossy black from its cover
    // `cover` (a: the share of a pixel it covers) over the square `quad`,
    // turned `angle` radians clockwise round its middle: the paint mirrors by
    // Fresnel a bright sky, a dark horizon, a mid ground and a soft light
    // from the top left as an eye above the square's middle sees them, the
    // lights staying as it turns; it casts a soft shadow `shadow` pixels down
    // and to the right.
    void lacquer(const Texture& cover, const Quad& quad, float angle, float shadow);

private:
    struct State;
    explicit Canvas(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
