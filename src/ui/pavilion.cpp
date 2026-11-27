#include "mm6r/ui/pavilion.h"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <tuple>

namespace mm6r::ui {

namespace {

constexpr float kUnits = 40.0f; // the corner's side
constexpr int kSamples = 4;     // a pixel's samples along each side

// The pavilion in the corner, units from its top left, fitted by hand clear
// of the clock's circle (centre 62, 62, radius 56): the near corner of the
// ground, the ends of the door wall and of the long wall, their tops (lower
// further off, as seen), the roof's eaves a little out of the walls and its top.
constexpr Vec2 kLeft{1.0f, 28.0f};
constexpr Vec2 kNear{11.0f, 30.5f};
constexpr Vec2 kRight{30.5f, 12.5f};
constexpr Vec2 kLeftTop{1.0f, 14.5f};
constexpr Vec2 kNearTop{11.0f, 16.0f};
constexpr Vec2 kRightTop{30.5f, 4.0f};
constexpr Vec2 kEaveLeft{0.3f, 15.1f};
constexpr Vec2 kEaveNear{11.0f, 17.1f};
constexpr Vec2 kEaveRight{31.3f, 4.4f};
constexpr Vec2 kApex{13.0f, 0.9f};
constexpr float kKnob = 0.7f; // the gilt knob on the top, its radius

// Textures across each face; the door wall is a door between two half walls.
constexpr float kDoorWall = 1.5f;
constexpr float kLongWall = 2.2f;
constexpr float kFrontRoof = 1.2f;
constexpr float kSideRoof = 2.2f;

// Light from the top left: the door wall faces it, the long wall turns away.
constexpr float kDoorLight = 1.0f;
constexpr float kLongLight = 0.72f;
constexpr float kFrontRoofLight = 0.95f;
constexpr float kSideRoofLight = 0.78f;

// The map from a quad (top left, top right, bottom right, bottom left) to the
// unit square, u across, v down: the inverse of the square's projection on it.
glm::mat3 squareFrom(const std::array<Vec2, 4>& q) {
    const float dx1 = q[1].x - q[2].x;
    const float dx2 = q[3].x - q[2].x;
    const float dx3 = q[0].x - q[1].x + q[2].x - q[3].x;
    const float dy1 = q[1].y - q[2].y;
    const float dy2 = q[3].y - q[2].y;
    const float dy3 = q[0].y - q[1].y + q[2].y - q[3].y;
    const float det = (dx1 * dy2) - (dx2 * dy1);
    const float g = ((dx3 * dy2) - (dx2 * dy3)) / det;
    const float h = ((dx1 * dy3) - (dx3 * dy1)) / det;
    // Columns: what u, v and 1 bring to (x w, y w, w).
    const glm::mat3 toQuad(q[1].x - q[0].x + (g * q[1].x), q[1].y - q[0].y + (g * q[1].y), g,
                           q[3].x - q[0].x + (h * q[3].x), q[3].y - q[0].y + (h * q[3].y), h, q[0].x, q[0].y,
                           1.0f);
    return glm::inverse(toQuad);
}

// u, v of `point` on a quad mapped by `fromQuad`; nullopt off it.
std::optional<Vec2> onQuad(const glm::mat3& fromQuad, Vec2 point) {
    const glm::vec3 r = fromQuad * glm::vec3(point, 1.0f);
    if (std::abs(r.z) < 1e-6f) {
        return std::nullopt;
    }
    const Vec2 uv(r.x / r.z, r.y / r.z);
    if (uv.x < 0.0f || uv.x > 1.0f || uv.y < 0.0f || uv.y > 1.0f) {
        return std::nullopt;
    }
    return uv;
}

// Weights of `point` on the triangle a, b, c; nullopt off it.
std::optional<glm::vec3> onTriangle(Vec2 a, Vec2 b, Vec2 c, Vec2 point) {
    const float area = ((b.x - a.x) * (c.y - a.y)) - ((c.x - a.x) * (b.y - a.y));
    const float wa = (((b.x - point.x) * (c.y - point.y)) - ((c.x - point.x) * (b.y - point.y))) / area;
    const float wb = (((c.x - point.x) * (a.y - point.y)) - ((a.x - point.x) * (c.y - point.y))) / area;
    const float wc = 1.0f - wa - wb;
    if (wa < 0.0f || wb < 0.0f || wc < 0.0f) {
        return std::nullopt;
    }
    return glm::vec3(wa, wb, wc);
}

// The texel at u (repeating) and v (0 top to 1 bottom); nullopt for none.
std::optional<glm::vec4> texel(const core::Image& image, float u, float v) {
    if (image.empty()) {
        return std::nullopt;
    }
    const float wrapped = u - std::floor(u);
    const auto x = std::min(static_cast<u32>(wrapped * static_cast<float>(image.width())), image.width() - 1);
    const auto y = std::min(static_cast<u32>(std::clamp(v, 0.0f, 1.0f) * static_cast<float>(image.height())),
                            image.height() - 1);
    const auto& pixel = image.at(x, y);
    if (pixel.a == 0) {
        return std::nullopt;
    }
    return glm::vec4(pixel.r, pixel.g, pixel.b, 255.0f);
}

} // namespace

core::Image pavilion(const core::Image& door, const core::Image& wall, const core::Image& roof, u32 pixels) {
    core::Image picture(pixels, pixels);
    if (pixels == 0) {
        return picture;
    }
    const glm::mat3 doorWall = squareFrom({kLeftTop, kNearTop, kNear, kLeft});
    const glm::mat3 longWall = squareFrom({kNearTop, kRightTop, kRight, kNear});
    const float unitsPerSample = kUnits / static_cast<float>(pixels * kSamples);

    // What one sample sees, front faces last.
    const auto sample = [&](Vec2 point) -> std::optional<glm::vec4> {
        std::optional<glm::vec4> seen;
        const auto shade = [](glm::vec4 colour, float light) {
            return glm::vec4(glm::vec3(colour) * light, colour.a);
        };
        if (const auto uv = onQuad(doorWall, point)) {
            // The door whole in the middle, the wall going on at its sides.
            const float across = (uv->x * kDoorWall) - ((kDoorWall - 1.0f) / 2.0f);
            const bool inDoor = across >= 0.0f && across < 1.0f;
            const auto colour = inDoor ? texel(door, across, uv->y) : texel(wall, across, uv->y);
            if (colour) {
                seen = shade(*colour, kDoorLight * (1.0f - (0.18f * uv->y)));
            }
        }
        if (const auto uv = onQuad(longWall, point)) {
            if (const auto colour = texel(wall, uv->x * kLongWall, uv->y)) {
                seen = shade(*colour, kLongLight * (1.0f - (0.18f * uv->y)));
            }
        }
        // The roof: v 0 at the top, 1 at the eaves (the band of its texture).
        for (const auto& [a, b, across, light] :
             {std::tuple{kEaveLeft, kEaveNear, kFrontRoof, kFrontRoofLight},
              std::tuple{kEaveNear, kEaveRight, kSideRoof, kSideRoofLight}}) {
            if (const auto w = onTriangle(a, b, kApex, point)) {
                const float u = (w->y * across) + (w->z * across * 0.5f);
                const float v = w->x + w->y;
                if (const auto colour = texel(roof, u, v)) {
                    seen = shade(*colour, light * (0.9f + (0.1f * (1.0f - v))));
                }
            }
        }
        // A gilt knob on the top, lit from the top left.
        if (!roof.empty()) {
            const Vec2 off = (point - kApex) / kKnob;
            if (glm::dot(off, off) <= 1.0f) {
                const float lit = std::clamp(1.0f - (glm::length(off + Vec2(0.45f)) * 0.7f), 0.0f, 1.0f);
                seen = glm::vec4(
                    glm::mix(glm::vec3(110.0f, 80.0f, 30.0f), glm::vec3(255.0f, 225.0f, 140.0f), lit),
                    255.0f);
            }
        }
        return seen;
    };

    for (u32 y = 0; y < pixels; ++y) {
        for (u32 x = 0; x < pixels; ++x) {
            glm::vec4 sum(0.0f);
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const Vec2 point(
                        (static_cast<float>((x * kSamples) + static_cast<u32>(sx)) + 0.5f) * unitsPerSample,
                        (static_cast<float>((y * kSamples) + static_cast<u32>(sy)) + 0.5f) * unitsPerSample);
                    if (const auto colour = sample(point)) {
                        sum += *colour;
                    }
                }
            }
            constexpr auto kCount = static_cast<float>(kSamples * kSamples);
            if (sum.a > 0.0f) {
                // Colour of what covers the pixel, its share the coverage.
                const glm::vec3 colour = glm::vec3(sum) * (255.0f / sum.a);
                picture.at(x, y) = {.r = static_cast<u8>(std::lround(std::min(colour.r, 255.0f))),
                                    .g = static_cast<u8>(std::lround(std::min(colour.g, 255.0f))),
                                    .b = static_cast<u8>(std::lround(std::min(colour.b, 255.0f))),
                                    .a = static_cast<u8>(std::lround(sum.a / kCount))};
            }
        }
    }
    return picture;
}

} // namespace mm6r::ui
