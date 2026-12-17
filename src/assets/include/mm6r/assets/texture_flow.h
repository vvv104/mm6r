#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/types.h"

namespace mm6r::assets {

// Direction across the streaks of a picture (cloud bands, wave crests), as a
// unit vector in texture coordinates (u right, v down): the axis along which
// brightness changes most, from the structure tensor of the luminance
// gradients (wrapping at the edges, as a tiled texture does). Of the two
// opposite directions the one with u >= 0 is returned (v >= 0 when u = 0).
// (1, 0) for an empty picture or one without a dominant direction.
[[nodiscard]] Vec2 acrossStreaks(const core::Image& image);

// The speed the original's water is assumed to move at, in textures
// per second, across its streaks (open-questions.md).
inline constexpr float kWaterSpeed = 0.03f;

} // namespace mm6r::assets
