#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/types.h"

#include <cstdint>
#include <utility>

namespace mm6r::ui {

// Shapes the overlay draws that the canvas has no primitive for, made as
// images once (06-ui-overlay.md): edges smoothed by the share of each pixel
// the shape covers.

// Keeps of `image` the oval inscribed in it: the alpha of each pixel times
// the share the oval covers, so the corners are gone.
void maskOval(core::Image& image);

// The side of an oval a tube runs along.
enum class ArcSide : std::uint8_t { Left, Right };

// What of a glass tube an image holds: the liquid (white, darker towards the
// walls, for tinting) or the glass over it (its walls and a highlight, to
// draw as it is).
enum class TubeLayer : std::uint8_t { Liquid, Glass };

// A tube along the edge of the oval inscribed in a box of `width` x `height`
// pixels, `thickness` pixels wide inwards, on `side` of the oval, from `span`
// degrees below its middle to `span` above (on the oval's parameter, 90 the
// whole half), its ends rounded.
[[nodiscard]] core::Image ovalTube(u32 width, u32 height, float thickness, ArcSide side, float span,
                                   TubeLayer layer);

// A whole ring along the edge of the oval inscribed in a box of `width` x
// `height` pixels, `thickness` pixels wide inwards, raised like a rounded
// rim: grey-white, lit from the top left as the tubes are, for tinting;
// `concave`: a groove instead, sunk where the rim rises.
[[nodiscard]] core::Image ovalRing(u32 width, u32 height, float thickness, bool concave = false);

// The rounded edge of the oval inscribed in a box of `width` x `height`
// pixels, `thickness` pixels wide inwards, as a Bevel node draws a box's: a
// quarter round turning from facing out at the edge to facing the viewer
// inside, lit from the top left; white where it faces the light more than
// the flat face, black where less, as transparent as the difference is
// small; `concave`: sunk instead.
[[nodiscard]] core::Image ovalBevel(u32 width, u32 height, float thickness, bool concave = false);

// A mark drawn on a round button.
enum class Mark : std::uint8_t { None, Plus, Minus };

// A round button `size` pixels across (06): the rim of the original's oval
// button `oval` (its part from `inner` of its half-axes out) bent round into a
// circle, inside it `face` stretched over the inner circle, or, when `face` is
// empty, the gold just inside the rim spread inwards; `mark` drawn dark on it.
[[nodiscard]] core::Image roundButton(const core::Image& oval, const core::Image& face, u32 size, float inner,
                                      Mark mark);

// The rows of the box that tube covers, ends included, as shares of its
// height from the top: where it begins and ends.
[[nodiscard]] std::pair<float, float> tubeRows(u32 height, float thickness, float span) noexcept;

} // namespace mm6r::ui
