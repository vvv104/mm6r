#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/types.h"

#include <utility>

namespace mm6r::ui {

// Shapes the overlay draws that the canvas has no primitive for, made as
// images once (06-ui-overlay.md): edges smoothed by the share of each pixel
// the shape covers.

// Keeps of `image` the oval inscribed in it: the alpha of each pixel times
// the share the oval covers, so the corners are gone.
void maskOval(core::Image& image);

// The side of an oval an arc runs along.
enum class ArcSide : std::uint8_t { Left, Right };

// A white band along the edge of the oval inscribed in a box of `width` x
// `height` pixels, `thickness` pixels wide inwards, on `side` of the oval,
// from `span` degrees below its middle to `span` above (measured on the
// oval's parameter, 90 the whole half).
[[nodiscard]] core::Image ovalArc(u32 width, u32 height, float thickness, ArcSide side, float span);

// The rows of the box the arc of `span` covers, as shares of its height
// from the top: where it begins and ends.
[[nodiscard]] std::pair<float, float> arcRows(float span) noexcept;

} // namespace mm6r::ui
