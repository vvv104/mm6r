#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/types.h"

namespace mm6r::ui {

// The picture of the rest button (the user's design, 06-ui-overlay.md): a
// striped pavilion of the original's map seen from a little above, three
// quarters on, made of its own textures — `door` (a wall with the door),
// `wall` and `roof` — in the top left corner of the screen beside the clock.
// The picture is the corner, `pixels` square for its 40 x 40 units; the
// pavilion stands in it clear of the clock's circle (centre 62, 62, radius 56
// units, as the layout puts the clock), its door wall facing down left, its
// long wall along the dial, lit from the top left; the rest is transparent.
// Textures repeat across a wall; an empty one leaves its faces out.
[[nodiscard]] core::Image pavilion(const core::Image& door, const core::Image& wall, const core::Image& roof,
                                   u32 pixels);

} // namespace mm6r::ui
