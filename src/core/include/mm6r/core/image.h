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

} // namespace mm6r::core
