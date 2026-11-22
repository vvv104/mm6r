#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace mm6r::data {

// A bitmap font of icons.lod (*.fnt, unpacked; 03-data-formats.md). Layout,
// little-endian:
//
//   0x000  u8 first character, u8 last character, u8 8, u8 0, u8 0,
//          u8 height in pixels, then zeros up to 0x20
//   0x020  256 glyphs, 12 bytes each: i32 space before, i32 width, i32 space after
//   0xC20  256 u32 offsets of the glyphs' pixels, from 0x1020
//   0x1020 pixels, a byte each, rows of `width`: 0 clear, 1 the shadow,
//          255 the letter
//
// Source: observed on the fonts of MM6.
class Font {
public:
    struct Glyph {
        int before = 0;                       // pixels of space before the letter
        int width = 0;                        // pixels of the letter
        int after = 0;                        // pixels of space after it
        std::span<const std::uint8_t> pixels; // width x height, rows from the top
    };

    static constexpr std::uint8_t kClear = 0;
    static constexpr std::uint8_t kShadow = 1;
    static constexpr std::uint8_t kInk = 255;

    // Fails on a font whose glyphs run past its end. `source` names it in errors.
    static core::Result<Font> parse(std::span<const std::byte> bytes, std::string_view source);

    [[nodiscard]] int height() const noexcept { return m_height; }
    [[nodiscard]] std::uint8_t first() const noexcept { return m_first; }
    [[nodiscard]] std::uint8_t last() const noexcept { return m_last; }

    // The glyph of a character (Windows-1252); empty outside first..last.
    // Its pixels are valid while the font lives.
    [[nodiscard]] Glyph glyph(std::uint8_t c) const noexcept;

    // How many pixels `text` takes on a line.
    [[nodiscard]] int width(std::string_view text) const noexcept;

private:
    struct Metrics {
        int before = 0;
        int width = 0;
        int after = 0;
        std::size_t offset = 0; // into m_pixels
    };

    int m_height = 0;
    std::uint8_t m_first = 0;
    std::uint8_t m_last = 0;
    std::vector<std::uint8_t> m_pixels;
    std::array<Metrics, 256> m_metrics{};
};

} // namespace mm6r::data
