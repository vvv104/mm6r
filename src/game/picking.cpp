#include "mm6r/game/picking.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mm6r::game {

namespace {

// Whether `point`, in the plane of the polygon, lies inside its outline.
bool within(std::span<const Vec3> points, Vec3 normal, Vec3 point) {
    // On the same side of every edge (either winding), its edges too.
    int positive = 0;
    int negative = 0;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Vec3 a = points[i];
        const Vec3 b = points[(i + 1) % points.size()];
        const float side = glm::dot(glm::cross(b - a, point - a), normal);
        positive += side > 0.0f ? 1 : 0;
        negative += side < 0.0f ? 1 : 0;
    }
    if (positive == 0 || negative == 0) {
        return true;
    }
    // Not all faces are convex: walls of the original go along an edge and
    // back again, down to a floor beside them. By the crossings of the
    // outline with a line from the point, seen along the normal's longest
    // part, an edge gone there and back counts for nothing.
    const Vec3 size = glm::abs(normal);
    int flat = 2;
    if (size.x >= size.y && size.x >= size.z) {
        flat = 0;
    } else if (size.y >= size.z) {
        flat = 1;
    }
    const int u = (flat + 1) % 3;
    const int v = (flat + 2) % 3;
    bool inside = false;
    for (std::size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
        const Vec3 a = points[i];
        const Vec3 b = points[j];
        if ((a[v] > point[v]) != (b[v] > point[v]) &&
            point[u] < ((b[u] - a[u]) * (point[v] - a[v]) / (b[v] - a[v])) + a[u]) {
            inside = !inside;
        }
    }
    return inside;
}

} // namespace

std::optional<float> rayPolygon(std::span<const Vec3> points, Vec3 normal, Vec3 origin, Vec3 direction,
                                float reach) {
    if (points.size() < 3 || glm::dot(normal, normal) <= 0.0f) {
        return std::nullopt;
    }
    normal = glm::normalize(normal);
    const float facing = glm::dot(direction, normal);
    if (std::abs(facing) < std::numeric_limits<float>::epsilon()) {
        return std::nullopt;
    }
    const float distance = glm::dot(points[0] - origin, normal) / facing;
    if (distance <= 0.0f || distance > reach) {
        return std::nullopt;
    }
    if (!within(points, normal, origin + (direction * distance))) {
        return std::nullopt;
    }
    return distance;
}

std::optional<float> rayCylinder(Vec3 base, float radius, float height, Vec3 origin, Vec3 direction,
                                 float reach) {
    const float top = base.z + height;
    const float dx = origin.x - base.x;
    const float dy = origin.y - base.y;
    const float r2 = radius * radius;
    if ((dx * dx) + (dy * dy) <= r2 && origin.z >= base.z && origin.z <= top) {
        return 0.0f;
    }
    std::optional<float> best;
    const auto consider = [&](float t) {
        if (t > 0.0f && t <= reach && (!best || t < *best)) {
            best = t;
        }
    };
    // The side.
    const float a = (direction.x * direction.x) + (direction.y * direction.y);
    if (a > std::numeric_limits<float>::epsilon()) {
        const float b = 2.0f * ((dx * direction.x) + (dy * direction.y));
        const float c = (dx * dx) + (dy * dy) - r2;
        const float discriminant = (b * b) - (4.0f * a * c);
        if (discriminant >= 0.0f) {
            const float t = (-b - std::sqrt(discriminant)) / (2.0f * a);
            const float z = origin.z + (direction.z * t);
            if (z >= base.z && z <= top) {
                consider(t);
            }
        }
    }
    // The top and the bottom.
    if (std::abs(direction.z) > std::numeric_limits<float>::epsilon()) {
        for (const float plane : {top, base.z}) {
            const float t = (plane - origin.z) / direction.z;
            const float x = origin.x + (direction.x * t) - base.x;
            const float y = origin.y + (direction.y * t) - base.y;
            if ((x * x) + (y * y) <= r2) {
                consider(t);
            }
        }
    }
    return best;
}

namespace {

Vec3 closestOnSegment(Vec3 a, Vec3 b, Vec3 point) {
    const Vec3 along = b - a;
    const float length = glm::dot(along, along);
    if (length <= 0.0f) {
        return a;
    }
    const float t = std::clamp(glm::dot(point - a, along) / length, 0.0f, 1.0f);
    return a + (along * t);
}

} // namespace

Vec3 closestOnPolygon(std::span<const Vec3> points, Vec3 normal, Vec3 point) {
    if (points.empty()) {
        return point;
    }
    if (points.size() < 3 || glm::dot(normal, normal) <= 0.0f) {
        Vec3 best = points[0];
        for (std::size_t i = 0; i + 1 < points.size(); ++i) {
            const Vec3 on = closestOnSegment(points[i], points[i + 1], point);
            if (glm::length(on - point) < glm::length(best - point)) {
                best = on;
            }
        }
        return best;
    }
    normal = glm::normalize(normal);
    const Vec3 projected = point - (normal * glm::dot(point - points[0], normal));
    if (within(points, normal, projected)) {
        return projected;
    }
    Vec3 best = points[0];
    float nearest = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Vec3 on = closestOnSegment(points[i], points[(i + 1) % points.size()], point);
        if (const float distance = glm::length(on - point); distance < nearest) {
            nearest = distance;
            best = on;
        }
    }
    return best;
}

Vec3 closestOnCylinder(Vec3 base, float radius, float height, Vec3 point) {
    Vec3 out = point;
    const Vec2 across = Vec2(point) - Vec2(base);
    if (const float off = glm::length(across); off > radius) {
        const Vec2 rim = Vec2(base) + (across * (radius / off));
        out.x = rim.x;
        out.y = rim.y;
    }
    out.z = std::clamp(point.z, base.z, base.z + std::max(height, 0.0f));
    return out;
}

} // namespace mm6r::game
