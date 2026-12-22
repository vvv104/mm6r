#pragma once

#include "mm6r/core/types.h"

#include <cstddef>
#include <optional>
#include <span>

namespace mm6r::game {

// The monster the free look's cross aims at (the user's design, 08): a
// little help in aiming, not the pointer's whole view.

// A monster seen near the cross: how far its picture is from it (radians,
// 0 when the cross is on it) and the part of its hit points it has left.
struct AimSight {
    std::size_t index = 0;
    float gap = 0.0f;
    float health = 1.0f;
};

// The eye's ray and its sides, unit vectors at right angles.
struct AimRay {
    Vec3 eye{0.0f};
    Vec3 forward{1.0f, 0.0f, 0.0f};
    Vec3 right{0.0f, -1.0f, 0.0f};
    Vec3 above{0.0f, 0.0f, 1.0f};
};

// The angle from `ray` to the edge of a picture standing at `centre`,
// `halfWidth` to either side of it and `halfHeight` above and below (as
// World's view sees one); 0 when the ray goes through it, pi when it is not
// ahead of the eye.
[[nodiscard]] float aimGap(const AimRay& ray, Vec3 centre, float halfWidth, float halfHeight);

// The monster aimed at, the nearest to the cross: of those no farther than
// `cone` from it, the most wounded of those no more than `margin` farther
// than the nearest, of equals the nearest; but `held`, the one aimed at
// last, while it is seen no farther than `hold` and no more than `margin`
// farther than the nearest in the cone, so that the aim does not leap to and fro
// between two the cross is about as near to; none without one.
[[nodiscard]] std::optional<std::size_t> chooseAim(std::span<const AimSight> seen,
                                                   std::optional<std::size_t> held, float cone, float hold,
                                                   float margin);

} // namespace mm6r::game
