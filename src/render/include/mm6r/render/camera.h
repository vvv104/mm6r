#pragma once

#include "mm6r/core/types.h"

#include <glm/mat4x4.hpp>

#include <optional>

namespace mm6r::render {

// Free camera in map coordinates: right-handed, z up (05-rendering.md).
// Yaw 0 looks along +x and grows towards +y (counter-clockwise seen from
// above); pitch grows upwards and stays within +-89 degrees.
class Camera {
public:
    Vec3 position{0.0f};
    float yaw = 0.0f;   // radians
    float pitch = 0.0f; // radians
    // Vertical, radians: 52 degrees, measured on the 3D view of the original
    // (66 degrees across its 4:3 view; 05-rendering.md).
    float fieldOfView = 0.9075712f;
    float nearPlane = 16.0f; // map units
    float farPlane = 65536.0f;

    [[nodiscard]] Vec3 forward() const;
    [[nodiscard]] Vec3 right() const;
    // The direction from the eye through a point of the view, `point` from
    // -1 to 1 across it (x right, y up), the view `aspect` times as wide as
    // high: what the pointer is on. (0, 0) is forward().
    [[nodiscard]] Vec3 through(Vec2 point, float aspect) const;
    // The other way: where `point` of the world is in the view, as
    // through's (beyond -1 to 1 off it); none behind the eye.
    [[nodiscard]] std::optional<Vec2> onView(Vec3 point, float aspect) const;

    // Moves along the view direction, to the right, and up the world z axis.
    void move(float forwardAmount, float rightAmount, float upAmount);
    void turn(float yawDelta, float pitchDelta);

    [[nodiscard]] glm::mat4 view() const;
    // `homogeneousDepth`: clip depth -1..1 (OpenGL) instead of 0..1.
    [[nodiscard]] glm::mat4 projection(float aspect, bool homogeneousDepth) const;
};

} // namespace mm6r::render
