#include "mm6r/ui/clock_face.h"

#include "mm6r/ui/shapes.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace mm6r::ui {

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kOpaque = 255.0f;

// The medallion of the engraving the face is cut from (a design choice of
// ours on the original's TIME_BG: its round ornament at the bottom right).
constexpr float kMedallionX = 260.0f;
constexpr float kMedallionY = 200.0f;
constexpr float kMedallionR = 98.0f;

// The parchment's tint and the ink of the face.
constexpr std::array<float, 3> kParchment{1.0f, 232.0f / 255.0f, 178.0f / 255.0f};
constexpr core::Rgba8 kInk{.r = 78, .g = 46, .b = 20, .a = 255};
constexpr core::Rgba8 kLines{.r = 90, .g = 62, .b = 34, .a = 255};

// The colour of `image` at (x, y) in its pixels, between its four nearest.
std::array<float, 4> sampleAt(const core::Image& image, float x, float y) {
    const float fx = std::clamp(x - 0.5f, 0.0f, static_cast<float>(image.width() - 1));
    const float fy = std::clamp(y - 0.5f, 0.0f, static_cast<float>(image.height() - 1));
    const auto x0 = static_cast<u32>(fx);
    const auto y0 = static_cast<u32>(fy);
    const u32 x1 = std::min(x0 + 1, image.width() - 1);
    const u32 y1 = std::min(y0 + 1, image.height() - 1);
    const float tx = fx - static_cast<float>(x0);
    const float ty = fy - static_cast<float>(y0);
    std::array<float, 4> out{};
    for (std::size_t c = 0; c < 4; ++c) {
        const auto at = [&](u32 px, u32 py) {
            const auto& p = image.at(px, py);
            return static_cast<float>(std::array<u8, 4>{p.r, p.g, p.b, p.a}[c]);
        };
        const float top = (at(x0, y0) * (1.0f - tx)) + (at(x1, y0) * tx);
        const float bottom = (at(x0, y1) * (1.0f - tx)) + (at(x1, y1) * tx);
        out[c] = (top * (1.0f - ty)) + (bottom * ty);
    }
    return out;
}

// `src` over `dst` with its top left at (x, y).
void over(core::Image& dst, const core::Image& src, int x, int y) {
    for (u32 sy = 0; sy < src.height(); ++sy) {
        for (u32 sx = 0; sx < src.width(); ++sx) {
            const int dx = x + static_cast<int>(sx);
            const int dy = y + static_cast<int>(sy);
            if (dx < 0 || dy < 0 || std::cmp_greater_equal(dx, dst.width()) ||
                std::cmp_greater_equal(dy, dst.height())) {
                continue;
            }
            const auto& s = src.at(sx, sy);
            auto& d = dst.at(static_cast<u32>(dx), static_cast<u32>(dy));
            const float a = static_cast<float>(s.a) / kOpaque;
            const float da = static_cast<float>(d.a) / kOpaque;
            const float out = a + (da * (1.0f - a));
            if (out <= 0.0f) {
                continue;
            }
            const auto mix = [&](u8 sc, u8 dc) {
                return static_cast<u8>(std::lround(
                    ((static_cast<float>(sc) * a) + (static_cast<float>(dc) * da * (1.0f - a))) / out));
            };
            d = {.r = mix(s.r, d.r),
                 .g = mix(s.g, d.g),
                 .b = mix(s.b, d.b),
                 .a = static_cast<u8>(std::lround(out * kOpaque))};
        }
    }
}

// The share of the pixel (x, y) within `width` of the ring of radius `radius`
// round (cx, cy), or of a mark along the radius at a multiple of `step`
// radians from `from` to `to` of the radius: by 3 x 3 samples.
float coverage(float x, float y, float cx, float cy, const auto& inside) {
    constexpr int kSub = 3;
    int hits = 0;
    for (int sy = 0; sy < kSub; ++sy) {
        for (int sx = 0; sx < kSub; ++sx) {
            const float px = x + ((static_cast<float>(sx) + 0.5f) / kSub) - cx;
            const float py = y + ((static_cast<float>(sy) + 0.5f) / kSub) - cy;
            hits += inside(px, py) ? 1 : 0;
        }
    }
    return static_cast<float>(hits) / (kSub * kSub);
}

void tint(core::Rgba8& pixel, core::Rgba8 ink, float share) {
    const auto mix = [&](u8 base, u8 with) {
        return static_cast<u8>(
            std::lround((static_cast<float>(base) * (1.0f - share)) + (static_cast<float>(with) * share)));
    };
    pixel = {.r = mix(pixel.r, ink.r), .g = mix(pixel.g, ink.g), .b = mix(pixel.b, ink.b), .a = pixel.a};
}

} // namespace

core::Image scriptText(const data::Font& font, std::string_view text, float height, core::Rgba8 ink,
                       bool bold) {
    // The line at the font's own size, ink or not.
    const int lineWidth = std::max(1, font.width(text));
    const int lineHeight = std::max(1, font.height());
    std::vector<u8> line(static_cast<std::size_t>(lineWidth) * static_cast<std::size_t>(lineHeight), 0);
    int x = 0;
    for (const char c : text) {
        const auto glyph = font.glyph(static_cast<std::uint8_t>(c));
        x += glyph.before;
        for (int gy = 0; gy < lineHeight; ++gy) {
            for (int gx = 0; gx < glyph.width; ++gx) {
                const int lx = x + gx;
                const auto v =
                    glyph.pixels[(static_cast<std::size_t>(gy) * static_cast<std::size_t>(glyph.width)) +
                                 static_cast<std::size_t>(gx)];
                if (lx >= 0 && lx < lineWidth && v == data::Font::kInk) {
                    line[(static_cast<std::size_t>(gy) * static_cast<std::size_t>(lineWidth)) +
                         static_cast<std::size_t>(lx)] = 1;
                }
            }
        }
        x += glyph.width + glyph.after;
    }
    // Bold: each stroke a pixel wider to the right and lower.
    if (bold) {
        auto thick = line;
        for (int ly = 0; ly < lineHeight; ++ly) {
            for (int lx = 0; lx < lineWidth; ++lx) {
                const auto at = [&](int px, int py) {
                    return (static_cast<std::size_t>(py) * static_cast<std::size_t>(lineWidth)) +
                           static_cast<std::size_t>(px);
                };
                if ((lx > 0 && line[at(lx - 1, ly)] != 0) || (ly > 0 && line[at(lx, ly - 1)] != 0)) {
                    thick[at(lx, ly)] = 1;
                }
            }
        }
        line = std::move(thick);
    }
    // Scaled, each pixel the share of its 4 x 4 samples that fall on ink.
    const float k = height / static_cast<float>(lineHeight);
    const auto width = static_cast<u32>(std::max(1L, std::lround(static_cast<float>(lineWidth) * k)));
    const auto tall = static_cast<u32>(std::max(1L, std::lround(height)));
    core::Image out(width, tall);
    constexpr int kSub = 4;
    for (u32 y = 0; y < tall; ++y) {
        for (u32 x2 = 0; x2 < width; ++x2) {
            int hits = 0;
            for (int sy = 0; sy < kSub; ++sy) {
                for (int sx = 0; sx < kSub; ++sx) {
                    const auto lx = static_cast<int>(
                        (static_cast<float>(x2) + ((static_cast<float>(sx) + 0.5f) / kSub)) / k);
                    const auto ly = static_cast<int>(
                        (static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSub)) / k);
                    if (lx < lineWidth && ly < lineHeight &&
                        line[(static_cast<std::size_t>(ly) * static_cast<std::size_t>(lineWidth)) +
                             static_cast<std::size_t>(lx)] != 0) {
                        ++hits;
                    }
                }
            }
            out.at(x2, y) = {
                .r = ink.r, .g = ink.g, .b = ink.b, .a = static_cast<u8>(255 * hits / (kSub * kSub))};
        }
    }
    return out;
}

core::Image circleCut(const core::Image& picture, u32 size) {
    core::Image out(size, size);
    const float kx = static_cast<float>(picture.width()) / static_cast<float>(size);
    const float ky = static_cast<float>(picture.height()) / static_cast<float>(size);
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            const auto c =
                sampleAt(picture, (static_cast<float>(x) + 0.5f) * kx, (static_cast<float>(y) + 0.5f) * ky);
            out.at(x, y) = {.r = static_cast<u8>(std::lround(c[0])),
                            .g = static_cast<u8>(std::lround(c[1])),
                            .b = static_cast<u8>(std::lround(c[2])),
                            .a = static_cast<u8>(std::lround(c[3]))};
        }
    }
    maskOval(out);
    return out;
}

core::Image clockFace(const core::Image& engraving, const data::Font& script, u32 size) {
    // The medallion stretched over the face, softened and tinted as paper.
    core::Image face(size, size);
    const float k = (2.0f * kMedallionR) / static_cast<float>(size);
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            const auto c =
                sampleAt(engraving, kMedallionX - kMedallionR + ((static_cast<float>(x) + 0.5f) * k),
                         kMedallionY - kMedallionR + ((static_cast<float>(y) + 0.5f) * k));
            const auto paper = [&](float v, float t) {
                constexpr float kContrast = 0.75f;
                constexpr float kBright = 1.12f;
                const float soft = 128.0f + ((v - 128.0f) * kContrast);
                return static_cast<u8>(std::clamp(std::lround(soft * t * kBright), 0L, 255L));
            };
            face.at(x, y) = {.r = paper(c[0], kParchment[0]),
                             .g = paper(c[1], kParchment[1]),
                             .b = paper(c[2], kParchment[2]),
                             .a = 255};
        }
    }
    maskOval(face);
    // A ring inside the edge and the minutes and hours marked on it.
    const float r = static_cast<float>(size) / 2.0f;
    const float line = std::max(1.0f, r * 0.018f);
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            const float share =
                coverage(static_cast<float>(x), static_cast<float>(y), r, r, [&](float px, float py) {
                    const float rho = std::hypot(px, py);
                    if (std::abs(rho - (r * 0.97f)) < line / 2.0f) {
                        return true;
                    }
                    const float angle = std::atan2(px, -py); // clockwise from twelve
                    const float minute = std::round(angle / (kPi / 30.0f));
                    const bool hour = static_cast<int>(minute) % 5 == 0;
                    const float off = std::abs(std::sin(angle - (minute * kPi / 30.0f))) * rho;
                    const float from = r * (hour ? 0.90f : 0.93f);
                    return rho >= from && rho <= r * 0.96f && off < (hour ? line : line * 0.5f);
                });
            if (share > 0.0f) {
                tint(face.at(x, y), kLines, share);
            }
        }
    }
    // The hours in the script, upright.
    for (int h = 1; h <= 12; ++h) {
        const auto text = scriptText(script, std::to_string(h), r * 0.2f, kInk);
        const float angle = static_cast<float>(h) * kPi / 6.0f;
        const float cx = r + (std::sin(angle) * r * 0.79f);
        const float cy = r - (std::cos(angle) * r * 0.79f);
        over(face, text, static_cast<int>(std::lround(cx - (static_cast<float>(text.width()) / 2.0f))),
             static_cast<int>(std::lround(cy - (static_cast<float>(text.height()) / 2.0f))));
    }
    return face;
}

core::Image silverHand(u32 size, float angle, float length, float width) {
    // Worked out at twice the size, then halved.
    constexpr int kFine = 2;
    const int n = static_cast<int>(size) * kFine;
    const float c = static_cast<float>(n) / 2.0f;
    const float len = length * kFine;
    const float w = width * kFine;
    const float dirX = std::sin(angle);
    const float dirY = -std::cos(angle);
    // Whether the point (along u, across v) of the hand is in it.
    const float pomme = len * 0.66f;
    const float pommeR = w * 2.4f;
    const float tail = len * 0.2f;
    const auto inside = [&](float u, float v) {
        const float av = std::abs(v);
        const auto ring = [&](float cu, float cv, float radius, float half) {
            return std::abs(std::hypot(u - cu, v - cv) - radius) <= half;
        };
        const auto between = [](float t, float t0, float t1, float a, float b) {
            return a + ((b - a) * (t - t0) / (t1 - t0));
        };
        if (std::hypot(u, v) <= w * 1.6f) {
            return true; // the hub
        }
        if (ring(-tail, 0.0f, w * 2.1f, w * 0.45f)) {
            return true; // the counterweight
        }
        if (u >= -tail && u <= 0.0f && av <= between(u, -tail, 0.0f, w * 0.45f, w * 0.9f)) {
            return true;
        }
        if (u >= 0.0f && u <= pomme - pommeR &&
            av <= between(u, 0.0f, pomme - pommeR, w * 0.95f, w * 0.55f)) {
            return true; // the shaft
        }
        if (ring(pomme, 0.0f, pommeR, w * 0.42f)) {
            return true; // the pomme
        }
        const float tipFrom = pomme + (pommeR * 0.8f);
        if (u >= tipFrom && u <= len && av <= between(u, tipFrom, len, w * 0.55f, 0.0f)) {
            return true; // the spear
        }
        const float lozA = pomme + (pommeR * 0.7f);
        const float lozB = pomme + (pommeR * 1.25f);
        const float lozNotch = pomme + (pommeR * 0.95f);
        // The arrowhead at the spear's foot: a triangle with a notch at its back.
        const bool inArrow = u >= lozA && u <= lozB && av <= between(u, lozA, lozB, w * 1.2f, 0.0f);
        const bool inNotch = u >= lozA && u <= lozNotch && av <= between(u, lozA, lozNotch, w * 1.2f, 0.0f);
        if (inArrow && !inNotch) {
            return true;
        }
        // The curls: open rings beside the shaft, their gaps towards it.
        for (const auto& [at, radius] :
             std::array<std::array<float, 2>, 2>{{{len * 0.3f, w * 1.5f}, {len * 0.48f, w * 1.15f}}}) {
            for (const float side : {1.0f, -1.0f}) {
                const float cv = side * ((w * 0.6f) + (radius * 0.75f));
                if (ring(at, cv, radius, w * 0.28f)) {
                    const float du = u - at;
                    const float dv = (v - cv) * side; // outwards positive
                    const float off = std::atan2(du, dv);
                    if (std::abs(off) <= 140.0f * kPi / 180.0f) {
                        return true;
                    }
                }
            }
        }
        return false;
    };
    // The box of the hand, the widest of it round its line, and past it: the
    // rest of the picture is empty.
    const float wide = w * 4.0f;
    const auto box = [&](float from, float to, float direction) {
        const float least = std::min(from * direction, to * direction);
        const float most = std::max(from * direction, to * direction);
        return std::pair{std::clamp(static_cast<int>(std::floor(c + least - wide)) - 1, 0, n),
                         std::clamp(static_cast<int>(std::ceil(c + most + wide)) + 1, 0, n)};
    };
    const auto [left, right] = box(-tail, len, dirX);
    const auto [top, bottom] = box(-tail, len, dirY);
    std::vector<u8> mask(static_cast<std::size_t>(n) * static_cast<std::size_t>(n), 0);
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            const float dx = (static_cast<float>(x) + 0.5f) - c;
            const float dy = (static_cast<float>(y) + 0.5f) - c;
            const float u = (dx * dirX) + (dy * dirY);
            const float v = (dx * -dirY) + (dy * dirX);
            mask[(static_cast<std::size_t>(y) * static_cast<std::size_t>(n)) + static_cast<std::size_t>(x)] =
                inside(u, v) ? 1 : 0;
        }
    }
    // How far in from the edge each pixel is (a chamfer distance, two passes).
    const auto at = [n](int x, int y) {
        return (static_cast<std::size_t>(y) * static_cast<std::size_t>(n)) + static_cast<std::size_t>(x);
    };
    constexpr float kFar = 1e6f;
    std::vector<float> dist(mask.size(), 0.0f);
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            if (mask[at(x, y)] != 0) {
                dist[at(x, y)] = kFar;
            }
        }
    }
    constexpr float kStraight = 1.0f;
    constexpr float kDiagonal = std::numbers::sqrt2_v<float>;
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            auto& d = dist[at(x, y)];
            if (d == 0.0f) {
                continue;
            }
            const auto near = [&](int nx, int ny, float step) {
                const float edge = (nx < 0 || ny < 0 || nx >= n || ny >= n) ? 0.0f : dist[at(nx, ny)];
                d = std::min(d, edge + step);
            };
            near(x - 1, y, kStraight);
            near(x, y - 1, kStraight);
            near(x - 1, y - 1, kDiagonal);
            near(x + 1, y - 1, kDiagonal);
        }
    }
    for (int y = bottom - 1; y >= top; --y) {
        for (int x = right - 1; x >= left; --x) {
            auto& d = dist[at(x, y)];
            if (d == 0.0f) {
                continue;
            }
            const auto near = [&](int nx, int ny, float step) {
                const float edge = (nx < 0 || ny < 0 || nx >= n || ny >= n) ? 0.0f : dist[at(nx, ny)];
                d = std::min(d, edge + step);
            };
            near(x + 1, y, kStraight);
            near(x, y + 1, kStraight);
            near(x + 1, y + 1, kDiagonal);
            near(x - 1, y + 1, kDiagonal);
        }
    }
    // A rounded relief: a quarter round over `bevel` from the edge in.
    const float bevel = std::max(1.0f, w * 0.9f);
    std::vector<float> height(mask.size(), 0.0f);
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            const float t = std::min(dist[at(x, y)] / bevel, 1.0f);
            height[at(x, y)] = std::sqrt(1.0f - ((1.0f - t) * (1.0f - t))) * bevel;
        }
    }
    // Light from the top left; the eye straight in front; what the polished
    // surface mirrors: a bright sky, a dark band at the horizon, a mid ground.
    const std::array<float, 3> light = [] {
        std::array<float, 3> l{-0.55f, -0.7f, 0.55f};
        const float len3 = std::hypot(l[0], l[1], l[2]);
        return std::array<float, 3>{l[0] / len3, l[1] / len3, l[2] / len3};
    }();
    std::vector<core::Rgba8> fine(mask.size());
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            if (mask[at(x, y)] == 0) {
                continue;
            }
            const auto h = [&](int px, int py) {
                return height[at(std::clamp(px, 0, n - 1), std::clamp(py, 0, n - 1))];
            };
            float nx = -(h(x + 1, y) - h(x - 1, y)) / 2.0f;
            float ny = -(h(x, y + 1) - h(x, y - 1)) / 2.0f;
            float nz = 1.0f;
            const float nl = std::hypot(nx, ny, nz);
            nx /= nl;
            ny /= nl;
            nz /= nl;
            const float rx = 2.0f * nz * nx;
            const float ry = 2.0f * nz * ny;
            const float rz = (2.0f * nz * nz) - 1.0f;
            const float up = -ry - (0.25f * rx);
            const float sky = 0.5f + (0.5f * std::tanh((up - 0.15f) * 9.0f));
            const float band = std::exp(-((up - 0.05f) / 0.12f) * ((up - 0.05f) / 0.12f));
            const float env = 0.32f + (0.68f * sky) - (0.28f * band);
            const float spec = std::max(0.0f, (rx * light[0]) + (ry * light[1]) + (rz * light[2]));
            const float v = std::clamp(0.04f + (0.92f * env) + (0.9f * std::pow(spec, 30.0f)) +
                                           (1.2f * std::pow(spec, 300.0f)),
                                       0.0f, 1.0f);
            fine[at(x, y)] = {.r = static_cast<u8>(std::lround(v * 0.93f * kOpaque)),
                              .g = static_cast<u8>(std::lround(v * 0.95f * kOpaque)),
                              .b = static_cast<u8>(std::lround(v * kOpaque)),
                              .a = 255};
        }
    }
    // Halved: the colours of the covered samples, the alpha by their share.
    core::Image out(size, size);
    const auto endX = static_cast<u32>((right + 1) / kFine);
    const auto endY = static_cast<u32>((bottom + 1) / kFine);
    for (u32 y = static_cast<u32>(top / kFine); y < endY; ++y) {
        for (u32 x = static_cast<u32>(left / kFine); x < endX; ++x) {
            std::array<float, 3> sum{};
            int hits = 0;
            for (int sy = 0; sy < kFine; ++sy) {
                for (int sx = 0; sx < kFine; ++sx) {
                    const auto i = at((static_cast<int>(x) * kFine) + sx, (static_cast<int>(y) * kFine) + sy);
                    if (mask[i] != 0) {
                        sum[0] += static_cast<float>(fine[i].r);
                        sum[1] += static_cast<float>(fine[i].g);
                        sum[2] += static_cast<float>(fine[i].b);
                        ++hits;
                    }
                }
            }
            if (hits > 0) {
                out.at(x, y) = {.r = static_cast<u8>(std::lround(sum[0] / static_cast<float>(hits))),
                                .g = static_cast<u8>(std::lround(sum[1] / static_cast<float>(hits))),
                                .b = static_cast<u8>(std::lround(sum[2] / static_cast<float>(hits))),
                                .a = static_cast<u8>(255 * hits / (kFine * kFine))};
            }
        }
    }
    // Its shadow on the face: below it, to the bottom right, soft.
    const int shift = std::max(1, static_cast<int>(std::lround(width * 0.8f)));
    const int blur = std::max(1, static_cast<int>(std::lround(width * 0.7f)));
    core::Image shaded(size, size);
    std::ranges::fill(shaded.pixels(), core::Rgba8{.r = 40, .g = 26, .b = 10, .a = 0});
    const auto shadeX = std::min(size, endX + static_cast<u32>(shift + blur));
    const auto shadeY = std::min(size, endY + static_cast<u32>(shift + blur));
    for (u32 y = static_cast<u32>(std::max(0, (top / kFine) + shift - blur)); y < shadeY; ++y) {
        for (u32 x = static_cast<u32>(std::max(0, (left / kFine) + shift - blur)); x < shadeX; ++x) {
            int total = 0;
            int count = 0;
            for (int by = -blur; by <= blur; ++by) {
                for (int bx = -blur; bx <= blur; ++bx) {
                    const int sx = static_cast<int>(x) - shift + bx;
                    const int sy = static_cast<int>(y) - shift + by;
                    if (sx >= 0 && sy >= 0 && std::cmp_less(sx, size) && std::cmp_less(sy, size)) {
                        total += out.at(static_cast<u32>(sx), static_cast<u32>(sy)).a;
                    }
                    ++count;
                }
            }
            constexpr float kShadow = 0.55f;
            shaded.at(x, y) = {.r = 40,
                               .g = 26,
                               .b = 10,
                               .a = static_cast<u8>(std::lround(static_cast<float>(total) /
                                                                static_cast<float>(count) * kShadow))};
        }
    }
    over(shaded, out, 0, 0);
    return shaded;
}

} // namespace mm6r::ui
