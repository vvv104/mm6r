#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/types.h"
#include "mm6r/data/font.h"

#include <array>
#include <string_view>
#include <vector>

namespace mm6r::assets {

// The glyphs of a bitmap font (data::Font) side by side in one image, to
// draw text with: the letter white, the shadow black, the rest clear; a
// tint colours the letter and leaves the shadow black.
class FontAtlas {
public:
    // A glyph's place on a line and in the image (texture coordinates, 0..1).
    struct Quad {
        Vec2 position{0.0f}; // top left, pixels
        Vec2 size{0.0f};
        Vec2 uvMin{0.0f};
        Vec2 uvMax{0.0f};
    };

    static FontAtlas build(const data::Font& font);

    [[nodiscard]] const core::Image& image() const noexcept { return m_image; }
    [[nodiscard]] int height() const noexcept { return m_height; }

    // How many pixels `text` takes at `scale`.
    [[nodiscard]] float width(std::string_view text, float scale) const noexcept;
    // Its width as the exe measures it (FUN_00442dd0): less the space
    // before the first letter and after the last.
    [[nodiscard]] float edgeWidth(std::string_view text, float scale) const noexcept;

    // The quads of `text` (Windows-1252) from `origin`, its top left, at
    // `scale`; characters the font lacks take no room.
    [[nodiscard]] std::vector<Quad> layout(std::string_view text, Vec2 origin, float scale) const;

    // `text` broken at spaces into lines no wider than `width` pixels at `scale`,
    // and at each line break.
    [[nodiscard]] std::vector<std::string_view> wrap(std::string_view text, float width, float scale) const;

private:
    struct Glyph {
        int x = 0; // in the image
        int width = 0;
        int before = 0;
        int after = 0;
    };

    core::Image m_image;
    int m_height = 0;
    std::array<Glyph, 256> m_glyphs{};
};

} // namespace mm6r::assets
