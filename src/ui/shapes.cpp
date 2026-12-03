#include "mm6r/ui/shapes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <string_view>
#include <tuple>
#include <utility>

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
        const bool bottom = side == ArcSide::Bottom;
        if (bottom ? dy < 0.0f : (side == ArcSide::Left) != (dx < 0.0f)) {
            return {};
        }
        // The middle line of the tube; the point's parameter on it, across
        // the tube (an end is cut across, not along it): from the middle row
        // on a side, from the lowest point at the bottom.
        const float ma = a - (thickness / 2.0f);
        const float mb = b - (thickness / 2.0f);
        const float parameter = bottom ? std::atan2(std::abs(dx) / ma, std::abs(dy) / mb)
                                       : std::atan2(std::abs(dy) / mb, std::abs(dx) / ma);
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
        const float ex = bottom ? ma * std::sin(span) * (dx < 0.0f ? -1.0f : 1.0f)
                                : ma * std::cos(span) * (side == ArcSide::Left ? -1.0f : 1.0f);
        const float ey = bottom ? mb * std::cos(span) : mb * std::sin(span) * (dy < 0.0f ? -1.0f : 1.0f);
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

core::Image ovalRing(u32 width, u32 height, float thickness, bool concave) {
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
                    const float lean = concave ? -across : across;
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

namespace {

// The marks of the pressed buttons (our design): outlines on the edges of
// the button's pixels, a pixel in a mark where its middle is inside.
using Outline = std::vector<Vec2>;

// The pixels from `from` to `to`, `to` past the last.
Outline box(Vec2 from, Vec2 to) {
    return {from, {to.x, from.y}, to, {from.x, to.y}};
}

Outline moved(Outline points, Vec2 by) {
    for (auto& p : points) {
        p += by;
    }
    return points;
}

// A band `width` wide from `a` to `b`.
Outline band(Vec2 a, Vec2 b, float width) {
    const Vec2 along = b - a;
    const float length = std::hypot(along.x, along.y);
    const Vec2 across = length > 0.0f ? Vec2(-along.y, along.x) * (width / 2.0f / length) : Vec2(0.0f);
    return {a + across, b + across, b - across, a - across};
}

// An ellipse round `centre` of the half axes `radii`.
Outline ellipse(Vec2 centre, Vec2 radii) {
    constexpr int kSteps = 32;
    Outline out;
    for (int i = 0; i < kSteps; ++i) {
        const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / kSteps;
        out.emplace_back(centre.x + (radii.x * std::cos(angle)), centre.y + (radii.y * std::sin(angle)));
    }
    return out;
}

// A circle round `centre` of `radius`.
Outline circle(Vec2 centre, float radius) {
    return ellipse(centre, {radius, radius});
}

// A stack of `coins` 9 wide seen from above, its left at `x`, its last row
// `bottom`: its side, its round bottom, a groove between each coin and the
// next, the top coin's rim and its face (the copper); with `gap`, first a
// pixel round it cut out of what is behind.
void coinStack(std::vector<PressedShape>& out, float x, float bottom, int coins, bool gap) {
    const float top = bottom - (2.0f * static_cast<float>(coins)) - 3.0f;
    const float middle = x + 4.5f;
    if (gap) {
        out.push_back({.outline = box({x - 1.0f, top + 1.0f}, {x + 10.0f, bottom + 2.0f}), .cut = true});
        out.push_back({.outline = ellipse({middle, top + 2.5f}, {5.5f, 3.5f}), .cut = true});
        out.push_back({.outline = ellipse({middle, bottom}, {5.5f, 3.0f}), .cut = true});
    }
    out.push_back({.outline = box({x, top + 2.0f}, {x + 9.0f, bottom + 1.0f})});
    out.push_back({.outline = ellipse({middle, bottom}, {4.5f, 2.0f})});
    for (int i = 1; i < coins; ++i) {
        const float y = top + 2.0f + (2.0f * static_cast<float>(i));
        out.push_back({.outline = box({x + 1.0f, y}, {x + 8.0f, y + 1.0f}), .cut = true});
    }
    out.push_back({.outline = ellipse({middle, top + 2.5f}, {4.5f, 2.5f})});
    out.push_back({.outline = ellipse({middle, top + 2.5f}, {3.5f, 1.5f}), .cut = true});
}

// Our digits 1 to 4, 5 pixels wide and 9 high, a stroke 2 wide.
constexpr std::array<std::array<std::string_view, 9>, 4> kDigits{{
    {"..##.", ".###.", "..##.", "..##.", "..##.", "..##.", "..##.", "..##.", ".####"},
    {".###.", "##.##", "...##", "...##", "..##.", ".##..", "##...", "##...", "#####"},
    {".###.", "##.##", "...##", "...##", "..##.", "...##", "...##", "##.##", ".###."},
    {"...##", "..###", ".####", "##.##", "##.##", "#####", "...##", "...##", "...##"},
}};

} // namespace

std::vector<PressedShape> engraving(Engraving which, Vec2 size) {
    // Laid out on the 61 x 28 of BUTTESC2, moved to the middle of `size`.
    const Vec2 by = (size - Vec2(61.0f, 28.0f)) / 2.0f;
    std::vector<PressedShape> out;
    const auto add = [&](Outline outline, bool cut = false) {
        out.push_back({.outline = moved(std::move(outline), by), .cut = cut});
    };
    if (which == Engraving::TakeAll) {
        // Two pixels right of where they were drawn, to look in the middle.
        const auto right = [](Outline outline) { return moved(std::move(outline), {2.0f, 0.0f}); };
        const auto put = [&](Outline outline, bool cut = false) { add(right(std::move(outline)), cut); };
        // A sword point up: a blade 3 wide, a guard, a grip and a pommel.
        put({{16.0f, 5.0f}, {17.0f, 5.0f}, {18.0f, 6.0f}, {18.0f, 18.0f}, {15.0f, 18.0f}, {15.0f, 6.0f}});
        put(box({13.0f, 18.0f}, {20.0f, 20.0f}));
        put(box({16.0f, 20.0f}, {17.0f, 23.0f}));
        put(box({15.0f, 23.0f}, {18.0f, 24.0f}));
        // A heater shield 11 wide, 15 high.
        put({{21.0f, 6.0f},
             {32.0f, 6.0f},
             {32.0f, 14.0f},
             {29.5f, 18.0f},
             {26.5f, 21.0f},
             {23.5f, 18.0f},
             {21.0f, 14.0f}});
        // A hollow arrow as the exit's: a short thick shaft and a broad head, a
        // pixel of their edge pressed in, the copper left inside.
        put(box({35.0f, 12.0f}, {41.0f, 16.0f}));
        put({{41.0f, 7.5f}, {47.0f, 13.5f}, {47.0f, 14.5f}, {41.0f, 20.5f}});
        put(box({36.0f, 13.0f}, {42.0f, 15.0f}), true);
        put({{42.0f, 10.0f}, {45.5f, 13.5f}, {45.5f, 14.5f}, {42.0f, 18.0f}}, true);
        return out;
    }
    if (which == Engraving::TakeGold) {
        // The far stack, then the near ones before it, a pixel apart from it.
        std::vector<PressedShape> stacks;
        coinStack(stacks, 18.0f, 18.0f, 6, false);
        coinStack(stacks, 13.0f, 22.0f, 2, true);
        coinStack(stacks, 23.0f, 22.0f, 4, true);
        for (auto& shape : stacks) {
            add(std::move(shape.outline), shape.cut);
        }
        // Take All's hollow arrow.
        add(box({37.0f, 12.0f}, {43.0f, 16.0f}));
        add({{43.0f, 7.5f}, {49.0f, 13.5f}, {49.0f, 14.5f}, {43.0f, 20.5f}});
        add(box({38.0f, 13.0f}, {44.0f, 15.0f}), true);
        add({{44.0f, 10.0f}, {47.5f, 13.5f}, {47.5f, 14.5f}, {44.0f, 18.0f}}, true);
        return out;
    }
    if (which == Engraving::Give1 || which == Engraving::Give2 || which == Engraving::Give3 ||
        which == Engraving::Give4) {
        // The hollow arrow and the number.
        add(box({20.0f, 12.0f}, {26.0f, 16.0f}));
        add({{26.0f, 7.5f}, {32.0f, 13.5f}, {32.0f, 14.5f}, {26.0f, 20.5f}});
        add(box({21.0f, 13.0f}, {27.0f, 15.0f}), true);
        add({{27.0f, 10.0f}, {30.5f, 13.5f}, {30.5f, 14.5f}, {27.0f, 18.0f}}, true);
        const auto digit = static_cast<std::size_t>(which) - static_cast<std::size_t>(Engraving::Give1);
        const auto& rows = kDigits.at(digit);
        for (std::size_t y = 0; y < rows.size(); ++y) {
            for (std::size_t x = 0; x < rows[y].size(); ++x) {
                if (rows[y][x] == '#') {
                    const Vec2 at(36.0f + static_cast<float>(x), 10.0f + static_cast<float>(y));
                    add(box(at, at + Vec2(1.0f)));
                }
            }
        }
        return out;
    }
    if (which == Engraving::Identify) {
        // A ring 2 thick and its handle down left, at 45 degrees.
        add(circle({35.0f, 9.0f}, 6.0f));
        add(circle({35.0f, 9.0f}, 4.0f), true);
        add(band({31.5f, 12.5f}, {23.0f, 21.0f}, 3.0f));
        return out;
    }
    if (which == Engraving::Repair) {
        // A hammer at 45 degrees, its head up right, over the top of an anvil.
        add(band({23.5f, 18.5f}, {32.5f, 9.5f}, 3.0f));
        add({{29.2f, 6.8f}, {32.8f, 3.2f}, {39.8f, 10.2f}, {36.2f, 13.8f}});
        add(box({21.0f, 21.0f}, {42.0f, 23.0f}));
        return out;
    }
    // A frame a pixel thick.
    add(box({17.0f, 3.0f}, {45.0f, 25.0f}));
    add(box({18.0f, 4.0f}, {44.0f, 24.0f}), true);
    // Against its left a sword over an axe.
    add({{21.0f, 5.0f}, {22.0f, 5.0f}, {23.0f, 6.0f}, {23.0f, 11.0f}, {20.0f, 11.0f}, {20.0f, 6.0f}});
    add(box({19.0f, 11.0f}, {24.0f, 12.0f}));
    add(box({21.0f, 12.0f}, {22.0f, 14.0f}));
    add(box({21.0f, 15.0f}, {22.0f, 23.0f}));
    add({{22.0f, 16.0f}, {24.0f, 15.0f}, {26.0f, 16.0f}, {26.0f, 20.0f}, {24.0f, 21.0f}, {22.0f, 20.0f}});
    // Beside them an arrow up of the frame's height.
    add(box({28.0f, 7.0f}, {29.0f, 23.0f}));
    add({{28.5f, 4.5f}, {31.5f, 8.0f}, {25.5f, 8.0f}});
    return out;
}

namespace {

// Whether `p` is inside `outline` (crossings of a ray to its right).
bool inside(const Outline& outline, Vec2 p) {
    bool in = false;
    for (std::size_t i = 0, j = outline.size() - 1; i < outline.size(); j = i++) {
        const Vec2 a = outline[i];
        const Vec2 b = outline[j];
        if ((a.y > p.y) != (b.y > p.y) && p.x < a.x + ((p.y - a.y) * (b.x - a.x) / (b.y - a.y))) {
            in = !in;
        }
    }
    return in;
}

} // namespace

core::Image pressedButton(const core::Image& button, std::array<u32, 4> area,
                          std::span<const PressedShape> shapes, u32 scale) {
    if (button.empty() || scale == 0) {
        return {};
    }
    // The copper where the button is transparent: the nearest of its row.
    core::Image copper = button;
    for (u32 y = 0; y < button.height(); ++y) {
        for (u32 x = 0; x < button.width(); ++x) {
            if (button.at(x, y).a != 0) {
                continue;
            }
            for (u32 d = 1; d < button.width(); ++d) {
                if (x >= d && button.at(x - d, y).a != 0) {
                    copper.at(x, y) = button.at(x - d, y);
                    break;
                }
                if (x + d < button.width() && button.at(x + d, y).a != 0) {
                    copper.at(x, y) = button.at(x + d, y);
                    break;
                }
            }
            copper.at(x, y).a = 255;
        }
    }
    // Its own mark wiped, row by row.
    const auto [x0, y0, x1, y1] = area;
    if (x0 > 0 && x1 < button.width() && y1 <= button.height() && x0 < x1 && y0 < y1) {
        for (u32 y = y0; y < y1; ++y) {
            const auto left = copper.at(x0 - 1, y);
            const auto right = copper.at(x1, y);
            for (u32 x = x0; x < x1; ++x) {
                const float t = static_cast<float>(x - x0 + 1) / static_cast<float>(x1 - x0 + 1);
                const auto mix = [t](u8 p, u8 q) {
                    return static_cast<u8>(
                        std::lround((static_cast<float>(p) * (1.0f - t)) + (static_cast<float>(q) * t)));
                };
                copper.at(x, y) = {.r = mix(left.r, right.r),
                                   .g = mix(left.g, right.g),
                                   .b = mix(left.b, right.b),
                                   .a = 255};
            }
        }
    }
    // Every pixel of the button: pressed in where the middle of it is inside
    // the shapes (the last of them that has it decides), its floor dark, its
    // edge (beside a pixel not pressed in) darker, its wall at the upper left
    // (below or right of one not pressed in) darkest.
    const u32 w = button.width();
    const u32 h = button.height();
    std::vector<bool> on(std::size_t{w} * h, false);
    for (u32 y = 0; y < h; ++y) {
        for (u32 x = 0; x < w; ++x) {
            const Vec2 middle(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
            bool in = false;
            for (const auto& shape : shapes) {
                if (shape.outline.size() >= 3 && inside(shape.outline, middle)) {
                    in = !shape.cut;
                }
            }
            on[(std::size_t{y} * w) + x] = in;
        }
    }
    const auto pressedAt = [&](int x, int y) {
        return x >= 0 && y >= 0 && std::cmp_less(x, w) && std::cmp_less(y, h) &&
               on[(static_cast<std::size_t>(y) * w) + static_cast<std::size_t>(x)];
    };
    constexpr float kFloor = 0.16f;
    constexpr float kEdge = 0.11f;
    constexpr float kWall = 0.05f;
    core::Image out(w * scale, h * scale);
    for (u32 y = 0; y < h; ++y) {
        for (u32 x = 0; x < w; ++x) {
            const int ix = static_cast<int>(x);
            const int iy = static_cast<int>(y);
            float shade = 1.0f;
            if (pressedAt(ix, iy)) {
                shade = kFloor;
                if (!pressedAt(ix + 1, iy) || !pressedAt(ix, iy + 1)) {
                    shade = kEdge;
                }
                if (!pressedAt(ix - 1, iy) || !pressedAt(ix, iy - 1) || !pressedAt(ix - 1, iy - 1)) {
                    shade = kWall;
                }
            }
            const auto& c = copper.at(x, y);
            const auto channel = [shade](u8 v) {
                return static_cast<u8>(std::clamp(std::lround(static_cast<float>(v) * shade), 0L, 255L));
            };
            // A transparent pixel as the original's, colour and all, so
            // that the engine blends its edge as it blends the original's.
            const core::Rgba8 pixel =
                button.at(x, y).a == 0
                    ? button.at(x, y)
                    : core::Rgba8{
                          .r = channel(c.r), .g = channel(c.g), .b = channel(c.b), .a = button.at(x, y).a};
            // Each of its pixels `scale` square, as the original's.
            for (u32 sy = 0; sy < scale; ++sy) {
                for (u32 sx = 0; sx < scale; ++sx) {
                    out.at((x * scale) + sx, (y * scale) + sy) = pixel;
                }
            }
        }
    }
    return out;
}

} // namespace mm6r::ui
