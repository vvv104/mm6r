#pragma once

#include "mm6r/core/types.h"

#include <cassert>
#include <cstddef>
#include <vector>

namespace mm6r::core {

struct Rgba8 {
    u8 r = 0;
    u8 g = 0;
    u8 b = 0;
    u8 a = 0;

    friend bool operator==(const Rgba8&, const Rgba8&) = default;
};

// RGBA8 image, rows top to bottom.
class Image {
public:
    Image() = default;
    Image(u32 width, u32 height) : m_width(width), m_height(height), m_pixels(std::size_t{width} * height) {}

    [[nodiscard]] u32 width() const noexcept { return m_width; }
    [[nodiscard]] u32 height() const noexcept { return m_height; }
    [[nodiscard]] bool empty() const noexcept { return m_pixels.empty(); }

    [[nodiscard]] Rgba8& at(u32 x, u32 y) {
        assert(x < m_width && y < m_height);
        return m_pixels[std::size_t{y} * m_width + x];
    }
    [[nodiscard]] const Rgba8& at(u32 x, u32 y) const {
        assert(x < m_width && y < m_height);
        return m_pixels[std::size_t{y} * m_width + x];
    }

    [[nodiscard]] const std::vector<Rgba8>& pixels() const noexcept { return m_pixels; }
    [[nodiscard]] std::vector<Rgba8>& pixels() noexcept { return m_pixels; }

private:
    u32 m_width = 0;
    u32 m_height = 0;
    std::vector<Rgba8> m_pixels;
};

// Half-size image (each dimension halved, at least 1): pixel (x, y) averages
// the 2x2 block at (2x, 2y), clipped to the image. Colours are averaged
// over the opaque pixels of the block only, so transparent pixels do not
// darken the edges; alpha is the plain average. Averages are rounded.
[[nodiscard]] Image downsample(const Image& image);

// Gives the fully transparent pixels of `image` the colour of their opaque
// neighbours (the average of the 8 round them, `passes` times outwards),
// alpha kept 0: a smoothed edge then blends the picture's own colours, not
// those of its transparent background (a pink halo round a keyed icon).
void bleedIntoTransparent(Image& image, int passes = 2);

// `src` laid over `dst` with its top left at (x, y) in `dst`'s pixels, by
// its alpha; what falls outside `dst` is cut off.
void drawOver(Image& dst, const Image& src, i64 x, i64 y);

// `image` made `width` x `height` (each at least 1): every pixel the average
// of the part of `image` it covers, each pixel there weighed by how much of it
// is covered and by its alpha (colours of transparent pixels do not show).
[[nodiscard]] Image shrunk(const Image& image, u32 width, u32 height);

// The middle of `image` of the shape of `width` x `height`, as large as
// fits (all its height or all its width), made that size as `shrunk`.
[[nodiscard]] Image middleShrunk(const Image& image, u32 width, u32 height);

// `image` turned `degrees` clockwise about its middle, on a picture as large
// as the box round it, what is not of it transparent; each pixel taken
// between its four nearest, by alpha.
[[nodiscard]] Image rotated(const Image& image, float degrees);

// Makes transparent the pixels of `colour` (its red, green and blue) that
// touch what is transparent, and those of it that touch them: an outline
// round a picture taken off, the same colour inside it kept.
void clearEdge(Image& image, Rgba8 colour);

// Makes every pure black pixel of `image` transparent, wherever it is, and
// bleeds the picture into them: the exe's drawing that leaves the colour 0
// out (FUN_0040b0c0: the arrows of the party creation).
void clearBlack(Image& image);

// Makes transparent a grey ground a picture is drawn on (the marble of the
// exe's panel): from the picture's edge, every pixel greyish (its channels
// at most `spread` apart) of a brightness (their mean) from `darkest` to
// `lightest` that touches the edge or one so made; the picture is bled into
// them.
void clearGround(Image& image, int spread, int darkest, int lightest);

// A mark `factor` times its pixels with its stepped edge made smooth: its
// coverage (alpha) blurred over about a pixel of it and cut again at the
// half, a ramp a pixel of the new one wide; its colour where it was covered
// as was, at the new edge that of the covered pixels nearby. `spread` is the
// spread of the blur in pixels of `image`: half a pixel rounds the steps'
// corners, a whole one makes a slope of steps two rows high straight. A
// factor below 2: the image as it is.
[[nodiscard]] Image smoothedEdges(const Image& image, u32 factor, float spread = 0.5f);

} // namespace mm6r::core
