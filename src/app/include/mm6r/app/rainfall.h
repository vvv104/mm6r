#pragma once

#include "mm6r/render/canvas.h"

#include <vector>

namespace mm6r::app {

// The rain over a view of `size` pixels, `seconds` into it, seen `yaw` and
// `pitch` radians round with a vertical field of `fieldOfView` (our own, the
// user's design; the exe draws no rain): thin streaks, as many as
// `strength` (0..1) asks, falling fast and carried sideways by `sideways`
// (the wind across the view, -1 to the left .. 1 to the right). They move
// with the view as it turns.
[[nodiscard]] std::vector<render::Canvas::Quad> raindrops(double seconds, float yaw, float pitch,
                                                          float fieldOfView, Vec2 size, float strength,
                                                          float sideways);

// How wet the ground is after `seconds` of the game's run from `wet`
// (0..1) under rain of `strength` (0..1): wet in some minutes of the game,
// dry in an hour or so.
[[nodiscard]] float wetness(float wet, float strength, double seconds);

} // namespace mm6r::app
