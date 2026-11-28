#include "mm6r/ui/shapes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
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

// The marks of the pressed buttons (our design): in the button's pixels.
using Outline = std::vector<Vec2>;

Outline moved(Outline points, Vec2 by) {
    for (auto& p : points) {
        p += by;
    }
    return points;
}

Outline box(Vec2 from, Vec2 to) {
    return {from, {to.x, from.y}, to, {from.x, to.y}};
}

// A sword point up: its length, the share of it its blade takes, the half
// widths of its blade, guard and grip, how far down its point widens, how
// thick its guard is.
struct Sword {
    float length = 0.0f;
    float bladeShare = 0.0f;
    float blade = 0.0f;
    float guard = 0.0f;
    float grip = 0.0f;
    float point = 0.0f;
    float guardThickness = 0.0f;
};

void sword(std::vector<PressedShape>& out, Vec2 at, const Sword& s) {
    const float end = s.length * s.bladeShare;
    out.push_back(
        {.outline = moved(
             {{0.0f, 0.0f}, {s.blade, s.point}, {s.blade, end}, {-s.blade, end}, {-s.blade, s.point}}, at)});
    out.push_back({.outline = moved(box({-s.guard, end}, {s.guard, end + s.guardThickness}), at)});
    out.push_back({.outline = moved(box({-s.grip, end + s.guardThickness}, {s.grip, s.length}), at)});
}

} // namespace

std::vector<PressedShape> engraving(Engraving which, Vec2 size) {
    const Vec2 middle = size / 2.0f;
    std::vector<PressedShape> out;
    if (which == Engraving::TakeAll) {
        // A sword, a shield and an arrow to the right, across the middle.
        constexpr float kSword = 14.0f;
        sword(out, middle + Vec2(-11.0f, -7.0f),
              {.length = kSword,
               .bladeShare = 0.68f,
               .blade = 0.9f,
               .guard = 2.4f,
               .grip = 0.6f,
               .point = 1.4f,
               .guardThickness = kSword * 0.11f});
        // The shield: a flat top, straight sides, then rounding in to a point.
        constexpr float kWidth = 7.6f;
        constexpr float kHeight = 11.0f;
        constexpr float kStraight = kHeight * 0.4f;
        constexpr int kSteps = 12;
        Outline shield{{0.0f, 0.0f}, {kWidth, 0.0f}};
        const auto side = [&](int step, float sign) {
            const float s = static_cast<float>(step) / kSteps;
            const float half = kWidth / 2.0f;
            const float reach = half * std::pow(std::max(0.0f, 1.0f - std::pow(s, 1.7f)), 0.65f);
            return Vec2(half + (sign * reach), kStraight + ((kHeight - kStraight) * s));
        };
        for (int step = 0; step <= kSteps; ++step) {
            shield.push_back(side(step, 1.0f));
        }
        for (int step = kSteps; step >= 0; --step) {
            shield.push_back(side(step, -1.0f));
        }
        out.push_back({.outline = moved(std::move(shield), middle + Vec2(-7.2f, -5.5f))});
        out.push_back({.outline = moved({{0.0f, -1.4f},
                                         {5.0f, -1.4f},
                                         {5.0f, -3.8f},
                                         {9.0f, 0.0f},
                                         {5.0f, 3.8f},
                                         {5.0f, 1.4f},
                                         {0.0f, 1.4f}},
                                        middle + Vec2(3.0f, 0.0f))});
        return out;
    }
    // A frame in the middle, its line 0.9 thick.
    constexpr Vec2 kHalf{13.0f, 10.4f};
    constexpr float kLine = 0.9f;
    const Vec2 from = middle - kHalf;
    const Vec2 to = middle + kHalf;
    out.push_back({.outline = box(from, to)});
    out.push_back({.outline = box(from + Vec2(kLine), to - Vec2(kLine)), .cut = true});
    // Against its left a sword, an axe and a sword, 5 high, 5.9 apart.
    constexpr float kSmall = 5.0f;
    constexpr float kApart = 5.9f;
    const Vec2 column = from + Vec2(3.0f, 1.7f);
    constexpr Sword kSmallSword{.length = kSmall,
                                .bladeShare = 0.66f,
                                .blade = 0.75f,
                                .guard = 1.6f,
                                .grip = 0.5f,
                                .point = 1.0f,
                                .guardThickness = 0.8f};
    sword(out, column, kSmallSword);
    {
        const Vec2 at = column + Vec2(0.0f, kApart);
        out.push_back({.outline = moved(box({-0.5f, 0.0f}, {0.5f, kSmall}), at)});
        // The axe's blade from its haft to a curved edge.
        constexpr int kEdge = 8;
        Outline blade{{0.3f, 0.7f}};
        for (int t = 0; t <= kEdge; ++t) {
            const float share = static_cast<float>(t) / kEdge;
            blade.emplace_back(2.3f + (0.6f * std::sin(std::numbers::pi_v<float> * share)),
                               -0.3f + (3.3f * share));
        }
        blade.emplace_back(0.3f, 2.3f);
        out.push_back({.outline = moved(std::move(blade), at)});
    }
    sword(out, column + Vec2(0.0f, 2.0f * kApart), kSmallSword);
    // Beside them a spear of the frame's height.
    const float spear = (to.y - from.y) - 3.6f;
    out.push_back({.outline = moved({{0.0f, 0.0f},
                                     {1.3f, 2.4f},
                                     {0.45f, 3.8f},
                                     {0.45f, spear},
                                     {-0.45f, spear},
                                     {-0.45f, 3.8f},
                                     {-1.3f, 2.4f}},
                                    from + Vec2(7.6f, 1.8f))});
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

// A field of shares, `width` wide.
struct Field {
    u32 width = 0;
    u32 height = 0;
    std::vector<float> values;
    [[nodiscard]] float at(int x, int y) const {
        if (x < 0 || y < 0 || std::cmp_greater_equal(x, width) || std::cmp_greater_equal(y, height)) {
            return 0.0f;
        }
        return values[(static_cast<std::size_t>(y) * width) + static_cast<std::size_t>(x)];
    }
};

// `field` softened by 1 2 1 across and down.
Field softened(const Field& field) {
    Field out = field;
    for (int pass = 0; pass < 2; ++pass) {
        const Field from = out;
        for (u32 y = 0; y < field.height; ++y) {
            for (u32 x = 0; x < field.width; ++x) {
                const int ix = static_cast<int>(x);
                const int iy = static_cast<int>(y);
                const float sum = pass == 0
                                      ? from.at(ix - 1, iy) + (2.0f * from.at(ix, iy)) + from.at(ix + 1, iy)
                                      : from.at(ix, iy - 1) + (2.0f * from.at(ix, iy)) + from.at(ix, iy + 1);
                out.values[(static_cast<std::size_t>(y) * field.width) + x] = sum / 4.0f;
            }
        }
    }
    return out;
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
    const u32 width = button.width() * scale;
    const u32 height = button.height() * scale;
    const auto unit = static_cast<float>(scale);
    // What of each pixel the shapes cover, and what the ellipse does.
    Field pressed{
        .width = width, .height = height, .values = std::vector<float>(std::size_t{width} * height)};
    core::Image out(width, height);
    const float rx = static_cast<float>(width) / 2.0f;
    const float ry = static_cast<float>(height) / 2.0f;
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            int covered = 0;
            int within = 0;
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const Vec2 at(static_cast<float>(x) + ((static_cast<float>(sx) + 0.5f) / kSamples),
                                  static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSamples));
                    const Vec2 e = (at - Vec2(rx, ry)) / Vec2(rx, ry);
                    within += (e.x * e.x) + (e.y * e.y) <= 1.0f ? 1 : 0;
                    bool on = false;
                    for (const auto& shape : shapes) {
                        if (shape.outline.size() >= 3 && inside(shape.outline, at / unit)) {
                            on = !shape.cut;
                        }
                    }
                    covered += on ? 1 : 0;
                }
            }
            pressed.values[(std::size_t{y} * width) + x] =
                static_cast<float>(covered) / (kSamples * kSamples);
            out.at(x, y).a =
                static_cast<u8>(std::lround(255.0f * static_cast<float>(within) / (kSamples * kSamples)));
        }
    }
    // The edge: inside, within `depth` of the outside; the wall at the upper
    // left: inside, where the shapes moved down right by `depth` are not.
    const int depth = static_cast<int>(std::max(1U, scale / 2));
    Field edge = pressed;
    Field wall = pressed;
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            const int ix = static_cast<int>(x);
            const int iy = static_cast<int>(y);
            float least = 1.0f;
            for (int dy = -depth; dy <= depth; ++dy) {
                for (int dx = -depth; dx <= depth; ++dx) {
                    least = std::min(least, pressed.at(ix + dx, iy + dy));
                }
            }
            const std::size_t i = (std::size_t{y} * width) + x;
            edge.values[i] = std::max(0.0f, pressed.values[i] - least);
            wall.values[i] = std::max(0.0f, pressed.values[i] - pressed.at(ix - depth, iy - depth));
        }
    }
    edge = softened(edge);
    wall = softened(wall);
    // The floor a sixth of the copper, its edge darker, its wall darkest.
    constexpr float kFloor = 0.16f;
    constexpr float kEdge = 0.11f;
    constexpr float kWall = 0.05f;
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            const auto c =
                sample(copper, (static_cast<float>(x) + 0.5f) / unit, (static_cast<float>(y) + 0.5f) / unit);
            const std::size_t i = (std::size_t{y} * width) + x;
            float shade = 1.0f + ((kFloor - 1.0f) * pressed.values[i]);
            shade += (kEdge - shade) * std::min(1.0f, edge.values[i]);
            shade += (kWall - shade) * std::min(1.0f, wall.values[i]);
            const auto channel = [shade](float v) {
                return static_cast<u8>(std::clamp(std::lround(v * shade), 0L, 255L));
            };
            out.at(x, y).r = channel(c[0]);
            out.at(x, y).g = channel(c[1]);
            out.at(x, y).b = channel(c[2]);
        }
    }
    return out;
}

} // namespace mm6r::ui
