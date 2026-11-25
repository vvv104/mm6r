#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/types.h"
#include "mm6r/data/font.h"

#include <string_view>

namespace mm6r::ui {

// The pictures of the clock of the main screen (06, the user's design): an
// old clock on parchment with cast silver hands. Each is made once and kept
// (assets::MadeImages); the edges smoothed.

// The face `size` pixels across: the medallion of `engraving` (the
// original's TIME_BG) tinted as yellowish parchment, cut round, the minutes
// and hours marked on its edge and the hours 1 to 12 written in `script`
// (the original's Book2.FNT).
[[nodiscard]] core::Image clockFace(const core::Image& engraving, const data::Font& script, u32 size);

// `text` written in `font`, `height` pixels tall, in `ink`; its shadow left
// out; `bold`: its strokes a pixel of the font thicker.
[[nodiscard]] core::Image scriptText(const data::Font& font, std::string_view text, float height,
                                     core::Rgba8 ink, bool bold = false);

// A hand of the clock over a square `size` pixels across, pointing `angle`
// radians clockwise from twelve, `length` pixels from the middle, `width`
// pixels its shaft: cast and polished silver lit from the top left (its
// rounded relief reflecting a bright sky above and a dark horizon), its
// filigree a counterweight ring, curls by the shaft, an open ring and a
// spear tip, its shadow on the face.
[[nodiscard]] core::Image silverHand(u32 size, float angle, float length, float width);

// `picture` stretched over `size` x `size` pixels and cut to the circle in it.
[[nodiscard]] core::Image circleCut(const core::Image& picture, u32 size);

} // namespace mm6r::ui
