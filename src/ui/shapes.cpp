#include "mm6r/ui/shapes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <tuple>

namespace mm6r::ui {

namespace {

// Each pixel is sampled at 4 x 4 points.
constexpr int kSamples = 4;
constexpr float kOpaque = 255.0f;

// Whether (px, py) is inside the oval of centre (cx, cy) and radii a, b.
bool inOval(float px, float py, float cx, float cy, float a, float b) {
    if (a <= 0.0f || b <= 0.0f) {
        return false;
    }
    const float dx = (px - cx) / a;
    const float dy = (py - cy) / b;
    return (dx * dx) + (dy * dy) <= 1.0f;
}

// The light falls from the top left (towards it, y down), on every tube alike.
constexpr float kLightX = -0.6f;
constexpr float kLightY = -0.8f;

// A point of a tube: whether it is in it, how far across it lies (0 at the
// inner wall, 1 at the outer one), and how much its outward side faces the
// light (-1 to 1).
struct TubePoint {
    bool inside = false;
    float across = 0.0f;
    float facing = 0.0f;
};

// How much the direction (x, y) faces the light.
float facingLight(float x, float y) {
    const float length = std::hypot(x, y);
    return length > 0.0f ? ((x * kLightX) + (y * kLightY)) / length : 0.0f;
}

// The tube of a box `width` x `height` at (px, py).
struct Tube {
    float a = 0.0f; // the outer radii
    float b = 0.0f;
    float thickness = 0.0f;
    ArcSide side = ArcSide::Left;
    float span = 0.0f; // radians

    [[nodiscard]] TubePoint at(float px, float py) const {
        const float dx = px - a;
        const float dy = py - b;
        if ((side == ArcSide::Left) != (dx < 0.0f)) {
            return {};
        }
        // The middle line of the tube; the point's parameter on it, across
        // the tube (an end is cut across, not along it).
        const float ma = a - (thickness / 2.0f);
        const float mb = b - (thickness / 2.0f);
        const float parameter = std::atan2(std::abs(dy) / mb, std::abs(dx) / ma);
        if (parameter <= span) {
            // Along the ray from the centre the walls are at 1/ko and 1/ki of the point.
            const float ko = std::hypot(dx / a, dy / b);
            const float ki = std::hypot(dx / (a - thickness), dy / (b - thickness));
            if (ko > 1.0f || ki < 1.0f || ko <= 0.0f) {
                return {};
            }
            const float outer = 1.0f / ko;
            const float inner = 1.0f / ki;
            // The oval's outward normal there.
            return {.inside = true,
                    .across = std::clamp((1.0f - inner) / (outer - inner), 0.0f, 1.0f),
                    .facing = facingLight(dx / (a * a), dy / (b * b))};
        }
        // A rounded end: a half disc around the end of the middle line, lit
        // as the tube is where it ends.
        const float ex = ma * std::cos(span) * (side == ArcSide::Left ? -1.0f : 1.0f);
        const float ey = mb * std::sin(span) * (dy < 0.0f ? -1.0f : 1.0f);
        const float distance = std::hypot(dx - ex, dy - ey);
        const float radius = thickness / 2.0f;
        if (distance > radius) {
            return {};
        }
        const float nx = ex / (ma * ma);
        const float ny = ey / (mb * mb);
        // Across the end by the distance from its centre, on the side of the
        // light: the walls and the highlight go round the whole end, over its
        // tip, as on a capsule.
        const float facing = facingLight(nx, ny);
        const float half = facing >= 0.0f ? 1.0f : -1.0f;
        return {.inside = true, .across = 0.5f + (0.5f * half * distance / radius), .facing = facing};
    }
};

// The colour of a tube's layer at a point: the liquid lit like a cylinder,
// brightest on the side towards the light, the glass its two walls and a
// highlight on that side.
core::Rgba8 tubeColour(TubeLayer layer, const TubePoint& point) {
    const float across = point.across;
    const float centred = (2.0f * across) - 1.0f;
    // Where across the tube the light strikes: towards the outer wall where
    // the oval faces the light, the inner one where it faces away.
    const float lightAt = 0.5f + (0.3f * point.facing);
    if (layer == TubeLayer::Liquid) {
        const float off = (across - lightAt) / (0.5f + std::abs(lightAt - 0.5f));
        const float lit = 0.15f + (0.85f * std::pow(std::max(0.0f, 1.0f - (off * off)), 0.75f));
        const auto value = static_cast<u8>(std::lround(kOpaque * lit));
        return {.r = value, .g = value, .b = value, .a = 255};
    }
    // The walls: the last eighth on each side.
    const float wall = std::max(0.0f, (std::abs(centred) - 0.75f) / 0.25f);
    const float highlight = std::max(0.0f, 1.0f - (std::abs(across - lightAt) / 0.08f));
    const float alpha = std::clamp(0.12f + (0.7f * wall) + (0.6f * highlight), 0.0f, 1.0f);
    const auto grey = static_cast<u8>(std::lround(kOpaque * (0.75f + (0.25f * highlight))));
    return {.r = grey, .g = grey, .b = grey, .a = static_cast<u8>(std::lround(kOpaque * alpha))};
}

} // namespace

void maskOval(core::Image& image) {
    const float cx = static_cast<float>(image.width()) / 2.0f;
    const float cy = static_cast<float>(image.height()) / 2.0f;
    for (u32 y = 0; y < image.height(); ++y) {
        for (u32 x = 0; x < image.width(); ++x) {
            int hits = 0;
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const float px = static_cast<float>(x) + ((static_cast<float>(sx) + 0.5f) / kSamples);
                    const float py = static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSamples);
                    hits += inOval(px, py, cx, cy, cx, cy) ? 1 : 0;
                }
            }
            auto& pixel = image.at(x, y);
            pixel.a = static_cast<u8>(pixel.a * hits / (kSamples * kSamples));
        }
    }
}

core::Image ovalTube(u32 width, u32 height, float thickness, ArcSide side, float span, TubeLayer layer) {
    core::Image image(width, height);
    const Tube tube{.a = static_cast<float>(width) / 2.0f,
                    .b = static_cast<float>(height) / 2.0f,
                    .thickness = thickness,
                    .side = side,
                    .span = span * std::numbers::pi_v<float> / 180.0f};
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            // The colour of the samples covered on average, the alpha by the share covered.
            int hits = 0;
            TubePoint mean{.inside = true};
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const auto point =
                        tube.at(static_cast<float>(x) + ((static_cast<float>(sx) + 0.5f) / kSamples),
                                static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSamples));
                    if (point.inside) {
                        ++hits;
                        mean.across += point.across;
                        mean.facing += point.facing;
                    }
                }
            }
            if (hits == 0) {
                continue;
            }
            mean.across /= static_cast<float>(hits);
            mean.facing /= static_cast<float>(hits);
            auto colour = tubeColour(layer, mean);
            colour.a = static_cast<u8>(colour.a * hits / (kSamples * kSamples));
            image.at(x, y) = colour;
        }
    }
    return image;
}

core::Image straightTube(u32 width, u32 height, TubeLayer layer) {
    core::Image image(width, height);
    const auto w = static_cast<float>(width);
    const float r = static_cast<float>(height) / 2.0f;
    // The top of a lying tube is its side towards the light.
    const float facing = facingLight(0.0f, -1.0f);
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            int hits = 0;
            float across = 0.0f;
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const float px = static_cast<float>(x) + ((static_cast<float>(sx) + 0.5f) / kSamples);
                    const float py = static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSamples);
                    const float cx = std::clamp(px, r, w - r);
                    const float distance = std::hypot(px - cx, py - r);
                    if (distance > r) {
                        continue;
                    }
                    ++hits;
                    // Along its length across by the height (1 at the top);
                    // on an end by the distance from its centre, on the side of the light.
                    across += px == cx ? 1.0f - (py / (2.0f * r)) : 0.5f + (0.5f * distance / r);
                }
            }
            if (hits == 0) {
                continue;
            }
            auto colour = tubeColour(
                layer, {.inside = true, .across = across / static_cast<float>(hits), .facing = facing});
            colour.a = static_cast<u8>(colour.a * hits / (kSamples * kSamples));
            image.at(x, y) = colour;
        }
    }
    return image;
}

namespace {

// How bright a raised rim is where its surface leans `lean` (-1 inwards to 1
// outwards) along the outward normal (nx, ny) of its edge, lit from the top
// left and from in front.
float rimLight(float nx, float ny, float lean) {
    constexpr float kLightZ = 0.9f;
    const float lightLength = std::hypot(kLightX, kLightY, kLightZ);
    const float up = std::sqrt(std::max(0.0f, 1.0f - (lean * lean)));
    const float lit = ((nx * lean * kLightX) + (ny * lean * kLightY) + (up * kLightZ)) / lightLength;
    const float shine = std::pow(std::max(0.0f, lit), 24.0f);
    return std::clamp(0.35f + (0.55f * std::max(0.0f, lit)) + (0.6f * shine), 0.0f, 1.0f);
}

} // namespace

namespace {

// The colour of `image` at (x, y) in its pixels, between its four nearest
// pixels, kept inside it.
std::array<float, 4> sample(const core::Image& image, float x, float y) {
    const float fx = std::clamp(x - 0.5f, 0.0f, static_cast<float>(image.width() - 1));
    const float fy = std::clamp(y - 0.5f, 0.0f, static_cast<float>(image.height() - 1));
    const auto x0 = static_cast<u32>(fx);
    const auto y0 = static_cast<u32>(fy);
    const u32 x1 = std::min(x0 + 1, image.width() - 1);
    const u32 y1 = std::min(y0 + 1, image.height() - 1);
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);
    std::array<float, 4> out{};
    for (const auto& [px, py, weight] :
         {std::tuple{x0, y0, (1.0f - tx) * (1.0f - ty)}, std::tuple{x1, y0, tx * (1.0f - ty)},
          std::tuple{x0, y1, (1.0f - tx) * ty}, std::tuple{x1, y1, tx * ty}}) {
        const auto& pixel = image.at(px, py);
        out[0] += weight * static_cast<float>(pixel.r);
        out[1] += weight * static_cast<float>(pixel.g);
        out[2] += weight * static_cast<float>(pixel.b);
        out[3] += weight * static_cast<float>(pixel.a);
    }
    return out;
}

// Whether (u, v) is inside the even five-pointed star of outer radius
// `outer` round (0, 0), point up.
bool inStar(float u, float v, float outer) {
    constexpr int kPoints = 5;
    // The inner corners of an even pentagram: cos 72 / cos 36 of the outer.
    const float inner = outer * std::cos(2.0f * std::numbers::pi_v<float> / kPoints) /
                        std::cos(std::numbers::pi_v<float> / kPoints);
    std::array<std::array<float, 2>, std::size_t{2} * kPoints> corners{};
    for (std::size_t n = 0; n < corners.size(); ++n) {
        const float a = (std::numbers::pi_v<float> * static_cast<float>(n) / kPoints) -
                        (std::numbers::pi_v<float> / 2.0f);
        const float r = n % 2 == 0 ? outer : inner;
        corners.at(n) = {r * std::cos(a), r * std::sin(a)};
    }
    bool inside = false;
    for (std::size_t i = 0, j = corners.size() - 1; i < corners.size(); j = i++) {
        const auto& [xi, yi] = corners.at(i);
        const auto& [xj, yj] = corners.at(j);
        if ((yi > v) != (yj > v) && u < ((xj - xi) * (v - yi) / (yj - yi)) + xi) {
            inside = !inside;
        }
    }
    return inside;
}

// Whether (u, v), from -1 to 1 across a button, is on its `mark`.
bool onMark(float u, float v, Mark mark) {
    constexpr float kLength = 0.55f;
    constexpr float kWidth = 0.17f;
    const bool across = std::abs(u) <= kLength && std::abs(v) <= kWidth;
    const bool down = std::abs(v) <= kLength && std::abs(u) <= kWidth;
    switch (mark) {
    case Mark::Plus:
        return across || down;
    case Mark::Minus:
        return across;
    case Mark::Star: {
        constexpr float kOuter = 0.66f;
        // Its top at -outer, its lower points at outer x cos 36: moved down by
        // half of what is left so that its height is centred.
        const float drop = kOuter * (1.0f - std::cos(std::numbers::pi_v<float> / 5.0f)) / 2.0f;
        return inStar(u, v - drop, kOuter);
    }
    case Mark::None:
        break;
    }
    return false;
}

} // namespace

core::Image roundButton(const core::Image& oval, const core::Image& face, u32 size, float inner, Mark mark) {
    // The dark of the original's marks.
    constexpr std::array<float, 4> kMark{24.0f, 18.0f, 8.0f, 255.0f};
    core::Image image(size, size);
    if (oval.empty() || size == 0) {
        return image;
    }
    const float half = static_cast<float>(size) / 2.0f;
    const float ox = static_cast<float>(oval.width()) / 2.0f;
    const float oy = static_cast<float>(oval.height()) / 2.0f;
    // The gold of the oval just inside its rim, all round.
    constexpr int kRound = 64;
    std::array<float, 4> gold{};
    for (int n = 0; n < kRound; ++n) {
        const float a = 2.0f * std::numbers::pi_v<float> * static_cast<float>(n) / kRound;
        const auto at =
            sample(oval, ox + (std::cos(a) * inner * 0.97f * ox), oy + (std::sin(a) * inner * 0.97f * oy));
        for (std::size_t c = 0; c < 4; ++c) {
            gold.at(c) += at.at(c) / kRound;
        }
    }
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            int hits = 0;
            std::array<float, 4> sum{};
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const float u =
                        ((static_cast<float>(x) + ((static_cast<float>(sx) + 0.5f) / kSamples)) / half) -
                        1.0f;
                    const float v =
                        ((static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSamples)) / half) -
                        1.0f;
                    const float r = std::hypot(u, v);
                    if (r > 1.0f) {
                        continue;
                    }
                    std::array<float, 4> colour{};
                    if (onMark(u, v, mark)) {
                        colour = kMark;
                    } else if (r >= inner) {
                        colour = sample(oval, ox + (u * ox), oy + (v * oy));
                    } else if (!face.empty()) {
                        colour = sample(face, ((u / inner) + 1.0f) * static_cast<float>(face.width()) / 2.0f,
                                        ((v / inner) + 1.0f) * static_cast<float>(face.height()) / 2.0f);
                    } else {
                        // A dome of the gold, lit from the top left.
                        const float du = u / inner;
                        const float dv = v / inner;
                        const float up = std::sqrt(std::max(0.0f, 1.0f - (du * du) - (dv * dv)));
                        const float lit =
                            ((du * kLightX) + (dv * kLightY) + up) / std::hypot(kLightX, kLightY, 1.0f);
                        const float shade = 0.55f + (0.6f * std::max(0.0f, lit));
                        colour = {gold[0] * shade, gold[1] * shade, gold[2] * shade, kOpaque};
                    }
                    for (std::size_t c = 0; c < 3; ++c) {
                        sum[c] += colour[c] * colour[3] / kOpaque;
                    }
                    sum[3] += colour[3];
                    ++hits;
                }
            }
            if (hits == 0 || sum[3] <= 0.0f) {
                continue;
            }
            // Colours weighed by their alpha; the alpha the share of the circle.
            const float alpha = sum[3] / static_cast<float>(kSamples * kSamples);
            const float weight = kOpaque / sum[3];
            image.at(x, y) = {.r = static_cast<u8>(std::clamp(std::lround(sum[0] * weight), 0L, 255L)),
                              .g = static_cast<u8>(std::clamp(std::lround(sum[1] * weight), 0L, 255L)),
                              .b = static_cast<u8>(std::clamp(std::lround(sum[2] * weight), 0L, 255L)),
                              .a = static_cast<u8>(std::clamp(std::lround(alpha), 0L, 255L))};
        }
    }
    return image;
}

core::Image rectFrame(u32 width, u32 height, float thickness) {
    core::Image image(width, height);
    const auto w = static_cast<float>(width);
    const auto h = static_cast<float>(height);
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            int hits = 0;
            float bright = 0.0f;
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const float px = static_cast<float>(x) + ((static_cast<float>(sx) + 0.5f) / kSamples);
                    const float py = static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSamples);
                    // The nearest edge and how far in from it.
                    const std::array<std::array<float, 3>, 4> edges{
                        {{px, -1.0f, 0.0f}, {w - px, 1.0f, 0.0f}, {py, 0.0f, -1.0f}, {h - py, 0.0f, 1.0f}}};
                    const auto& nearest =
                        *std::ranges::min_element(edges, {}, [](const auto& e) { return e[0]; });
                    if (nearest[0] > thickness) {
                        continue;
                    }
                    const float lean = 1.0f - (2.0f * nearest[0] / thickness);
                    bright += rimLight(nearest[1], nearest[2], lean);
                    ++hits;
                }
            }
            if (hits == 0) {
                continue;
            }
            const auto value = static_cast<u8>(std::lround(kOpaque * bright / static_cast<float>(hits)));
            image.at(x, y) = {
                .r = value, .g = value, .b = value, .a = static_cast<u8>(255 * hits / (kSamples * kSamples))};
        }
    }
    return image;
}

core::Image ovalRing(u32 width, u32 height, float thickness) {
    core::Image image(width, height);
    const float a = static_cast<float>(width) / 2.0f;
    const float b = static_cast<float>(height) / 2.0f;
    // The light falls from the top left and from in front.
    constexpr float kLightZ = 0.9f;
    const float lightLength = std::hypot(kLightX, kLightY, kLightZ);
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            int hits = 0;
            float bright = 0.0f;
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const float dx = static_cast<float>(x) + ((static_cast<float>(sx) + 0.5f) / kSamples) - a;
                    const float dy = static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSamples) - b;
                    const float ko = std::hypot(dx / a, dy / b);
                    const float ki = std::hypot(dx / (a - thickness), dy / (b - thickness));
                    if (ko > 1.0f || ki < 1.0f || ko <= 0.0f) {
                        continue;
                    }
                    // Across the rim, -1 at its inner edge to 1 at its outer;
                    // its surface leans that way, round like a bead.
                    const float outer = 1.0f / ko;
                    const float inner = 1.0f / ki;
                    const float across =
                        std::clamp((2.0f * (1.0f - inner) / (outer - inner)) - 1.0f, -1.0f, 1.0f);
                    const float nx0 = dx / (a * a);
                    const float ny0 = dy / (b * b);
                    const float flat = std::hypot(nx0, ny0);
                    const float lean = across;
                    const float up = std::sqrt(std::max(0.0f, 1.0f - (lean * lean)));
                    const float nx = flat > 0.0f ? nx0 / flat * lean : 0.0f;
                    const float ny = flat > 0.0f ? ny0 / flat * lean : 0.0f;
                    const float lit = ((nx * kLightX) + (ny * kLightY) + (up * kLightZ)) / lightLength;
                    const float shine = std::pow(std::max(0.0f, lit), 24.0f);
                    bright += std::clamp(0.35f + (0.55f * std::max(0.0f, lit)) + (0.6f * shine), 0.0f, 1.0f);
                    ++hits;
                }
            }
            if (hits == 0) {
                continue;
            }
            const auto value = static_cast<u8>(std::lround(kOpaque * bright / static_cast<float>(hits)));
            image.at(x, y) = {
                .r = value, .g = value, .b = value, .a = static_cast<u8>(255 * hits / (kSamples * kSamples))};
        }
    }
    return image;
}

std::pair<float, float> tubeRows(u32 height, float thickness, float span) noexcept {
    const auto h = static_cast<float>(height);
    if (h <= 0.0f) {
        return {0.0f, 1.0f};
    }
    const float middle = h / 2.0f;
    const float mb = middle - (thickness / 2.0f);
    const float reach = (mb * std::sin(span * std::numbers::pi_v<float> / 180.0f)) + (thickness / 2.0f);
    return {std::max(0.0f, (middle - reach) / h), std::min(1.0f, (middle + reach) / h)};
}

} // namespace mm6r::ui
