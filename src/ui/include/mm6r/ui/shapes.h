#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/types.h"

#include <array>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace mm6r::ui {

// Shapes the overlay draws that the canvas has no primitive for, made as
// images once (06-ui-overlay.md): edges smoothed by the share of each pixel
// the shape covers.

// Keeps of `image` the oval inscribed in it: the alpha of each pixel times
// the share the oval covers, so the corners are gone.
void maskOval(core::Image& image);

// The side of an oval a tube runs along.
enum class ArcSide : std::uint8_t { Left, Right, Bottom };

// A round tube along the edge of the oval inscribed in a box of `width` x
// `height` pixels, `thickness` pixels wide inwards, on `side` of the oval,
// from `span` degrees below its middle to `span` above (on the oval's
// parameter, 90 the whole half; at the bottom `span` degrees to each side of
// its lowest point), its ends rounded like a capsule's: the map of its surface
// for render::Canvas::tube (r, g: the x and y of the surface's normal, y down,
// 128 facing the viewer; a: the share of the pixel the tube covers).
[[nodiscard]] core::Image ovalTube(u32 width, u32 height, float thickness, ArcSide side, float span);

// A whole ring along the edge of the oval inscribed in a box of `width` x
// `height` pixels, `thickness` pixels wide inwards, raised like a rounded
// rim: grey-white, lit from the top left as the tubes are, for tinting;
// `concave`: a groove instead, sunk where the rim rises.
[[nodiscard]] core::Image ovalRing(u32 width, u32 height, float thickness, bool concave = false);

// A mark drawn on a round button.
enum class Mark : std::uint8_t { None, Plus, Minus };

// A round button `size` pixels across (06): the rim of the original's oval
// button `oval` (its part from `inner` of its half-axes out) bent round into a
// circle, inside it `face` stretched over the inner circle, or, when `face` is
// empty, the gold just inside the rim spread inwards; `mark` drawn dark on it.
[[nodiscard]] core::Image roundButton(const core::Image& oval, const core::Image& face, u32 size, float inner,
                                      Mark mark);

// A shape pressed into a button: its outline in the button's pixels, filled,
// or, `cut`, taken out of what the shapes before it filled.
struct PressedShape {
    std::vector<Vec2> outline;
    bool cut = false;
};

// The marks of our own pressed buttons (06), for a button `size` pixels big:
// Take All a pointed sword, a shield and a hollow arrow to the right; Pack a
// frame, a sword over an axe against its left and an arrow up of its height
// beside them, the rest of it empty; Give1 to Give4 a hollow arrow and the
// number of whom the bag goes to; Identify a magnifying glass at 45 degrees;
// Repair a hammer at 45 degrees over the top of an anvil; TakeGold three
// stacks of coins seen from above, the far one the highest, the left the
// lowest, the right between, close together, and Take All's arrow.
enum class Engraving : std::uint8_t { TakeAll, TakeGold, Pack, Give1, Give2, Give3, Give4, Identify, Repair };
[[nodiscard]] std::vector<PressedShape> engraving(Engraving which, Vec2 size);

// The door and arrow of the original's exit oval BUTTESC2: left, top, right,
// bottom, the last two past it.
inline constexpr std::array<u32, 4> kExitOvalMark{18, 4, 40, 26};
// How many times the original's pixels a pressed button is made: once, an
// image as the original's icons, which the engine stretches as it does them.
inline constexpr u32 kPressedScale = 1;
// The version of the pressed buttons' drawing, in the keys of the made
// images: a new one makes them anew (raise it on any change of the marks).
inline constexpr int kPressedVersion = 6;

// One of the original's oval buttons with marks of ours pressed into its
// copper (06), `scale` times its pixels, each of them `scale` square (its
// stepped edge and its copper as the original's): its own mark (within
// `area`) wiped, each row from the colour left of the area to the colour
// right of it (where `button` is transparent its row's nearest colour);
// `shapes` pressed in smooth, their floor dark, their edge darker, their
// wall at the upper left, in the shadow of the light from there, darkest.
[[nodiscard]] core::Image pressedButton(const core::Image& button, std::array<u32, 4> area,
                                        std::span<const PressedShape> shapes, u32 scale);

// A blank button (`button`, its own mark wiped) with `mark` stamped into its
// copper as a press does, the mark's top left at (`x`, `y`) of the button's
// pixels, at the button's own size: the stamp the mark where it is covered
// (its alpha), its slopes straight (core::smoothedEdges over a whole pixel),
// `factor` times finer; the copper bent round it smoothly, the floor flat,
// each part lit by the light from the upper left as its slope turns it (the
// wall at the upper left in shadow, the one at the lower right lit) and
// darker as deep as it lies; each pixel of the button the mean of its parts,
// so that the engine stretches the button and the stamp together as the
// original's.
[[nodiscard]] core::Image pressedMark(const core::Image& button, const core::Image& mark, u32 x, u32 y,
                                      u32 factor);

// The rows of the box that tube covers, ends included, as shares of its
// height from the top: where it begins and ends.
[[nodiscard]] std::pair<float, float> tubeRows(u32 height, float thickness, float span) noexcept;

} // namespace mm6r::ui
