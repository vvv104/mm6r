#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/data/font.h"

#include <string>
#include <string_view>
#include <vector>

namespace mm6r::ui {

// The pictures of the clock of the main screen (06, the user's design): an
// old clock on parchment with flat hands of black lacquered sheet metal.
// Each is made once and kept (assets::MadeImages); the edges smoothed.

// Where the moon's picture lies on the face, under twelve: its middle this
// share of the face's radius above the face's middle, its radius this share
// of it.
inline constexpr float kClockMoonAbove = 0.38f;
inline constexpr float kClockMoonRadius = 0.2f;

// A straight stroke of the engraving on the face, from `from` to `to` in
// units of the face's radius from its middle, y down.
struct ClockStroke {
    Vec2 from{0.0f};
    Vec2 to{0.0f};
};

// Reads the strokes of the face (ui/models/clock_strokes.json, the user's
// drawing): {"strokes": [[x0, y0, x1, y1], ...]}, each of some length, within
// the face. `name` is for the messages.
[[nodiscard]] core::Result<std::vector<ClockStroke>> parseClockStrokes(std::string_view text,
                                                                       std::string_view name);

// `value` (1 to 3999) in Roman numerals, as clocks write them (IV, IX).
[[nodiscard]] std::string romanNumeral(int value);

// The face `size` pixels across, tinted as yellowish parchment and cut round:
// paper of the mean colour of `engraving` (the original's TIME_BG) with a
// fine grain, `strokes` engraved on it thin and tapering, and the medallion
// of the engraving cut out over it under the moon, its round disc a little
// wider than the moon; the minutes and hours marked on its edge and the hours
// in Roman numerals as a clock's, I to XII, their feet towards the middle.
[[nodiscard]] core::Image clockFace(const core::Image& engraving, const std::vector<ClockStroke>& strokes,
                                    u32 size);

// `text` written in `font`, `height` pixels tall, in `ink`; its shadow left
// out; `bold`: its strokes a pixel of the font thicker.
[[nodiscard]] core::Image scriptText(const data::Font& font, std::string_view text, float height,
                                     core::Rgba8 ink, bool bold = false);

// The cover of a hand over a square `size` pixels across, pointing to
// twelve from the middle, `length` pixels long, for render::Canvas::lacquer,
// from its `silhouette` (its alpha; the hand pointing up, its tip at the top
// edge, its hub in the middle of the width and half the width above the
// bottom edge): white, its alpha the share of each pixel it covers.
[[nodiscard]] core::Image handCover(u32 size, const core::Image& silhouette, float length);

// `picture` in a cool steel grey, each pixel as light as it was, its alpha
// kept: the clock's face at night (the user's design).
[[nodiscard]] core::Image steeled(const core::Image& picture);

// `picture` stretched over `size` x `size` pixels and cut to the circle in it.
[[nodiscard]] core::Image circleCut(const core::Image& picture, u32 size);

} // namespace mm6r::ui
