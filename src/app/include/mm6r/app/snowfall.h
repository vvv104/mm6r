#pragma once

#include "mm6r/core/image.h"
#include "mm6r/render/canvas.h"

#include <vector>

namespace mm6r::app {

// The snow over a view of `size` pixels, `seconds` into it, seen `yaw` and
// `pitch` radians round with a vertical field of `fieldOfView` (SetSnow; read
// from the exe): 700 small flakes, 250 twice and 50 four times as big, the
// bigger the faster (45, 120 and 240 pixels a second of its view 344 high,
// its steps taken at 30 frames a second), each swaying as it falls. Ours
// move with the view as it turns, the exe's by 10 pixels.
[[nodiscard]] std::vector<render::Canvas::Quad> snowflakes(double seconds, float yaw, float pitch,
                                                           float fieldOfView, Vec2 size);

// The picture of a flake `side` pixels square (our own, the user's design),
// white on transparent: a soft round one, or with `crystal` a six-armed
// snowflake, each arm with two pairs of branches.
[[nodiscard]] core::Image snowflakePicture(int side, bool crystal);

} // namespace mm6r::app
