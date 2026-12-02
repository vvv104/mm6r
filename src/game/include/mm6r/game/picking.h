#pragma once

#include "mm6r/core/types.h"

#include <optional>
#include <span>

namespace mm6r::game {

// How far along a ray from `origin` along the unit `direction` it meets the
// convex polygon `points` lying in the plane with normal `normal`, from either
// side; nullopt if it misses, runs along the plane, or meets it behind the
// origin or beyond `reach`.
[[nodiscard]] std::optional<float> rayPolygon(std::span<const Vec3> points, Vec3 normal, Vec3 origin,
                                              Vec3 direction, float reach);

// How far along the ray it meets the upright cylinder standing on `base`
// (its bottom centre) with `radius` and `height`, from outside; nullopt as
// for rayPolygon. A ray starting inside meets it at once.
[[nodiscard]] std::optional<float> rayCylinder(Vec3 base, float radius, float height, Vec3 origin,
                                               Vec3 direction, float reach);

// The point of the convex polygon `points` (in the plane with normal
// `normal`) nearest to `point`; `point` itself projected when it lies
// over the polygon, else the nearest point of its edges.
[[nodiscard]] Vec3 closestOnPolygon(std::span<const Vec3> points, Vec3 normal, Vec3 point);

// The point of the upright cylinder standing on `base` with `radius` and
// `height` nearest to `point` (`point` itself when inside).
[[nodiscard]] Vec3 closestOnCylinder(Vec3 base, float radius, float height, Vec3 point);

} // namespace mm6r::game
