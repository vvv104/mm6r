#include "mm6r/ui/clock_face.h"

#include "mm6r/ui/shapes.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace mm6r::ui {

using core::makeError;
using core::Result;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kOpaque = 255.0f;

// The medallion of the engraving (the original's TIME_BG, its ornament at
// the bottom right), measured in it: the round disc in its middle, which lies
// under the moon, this much wider than the moon; and the oval it is cut out
// along, its edge fading over this share of it.
constexpr float kDiscX = 257.0f;
constexpr float kDiscY = 215.0f;
constexpr float kDiscR = 40.0f;
constexpr float kDiscOverMoon = 1.1f;
constexpr float kMedallionX = 258.0f;
constexpr float kMedallionY = 212.0f;
constexpr float kMedallionRX = 96.0f;
constexpr float kMedallionRY = 80.0f;
constexpr float kMedallionFade = 0.12f;

// The paper's grain (how far a grain of the engraving's pixel size strays
// from the paper's colour, either way) and the strokes on it: how much darker
// they are at their darkest, half their width (a share of the face's
// radius), and the share of their length over which they taper at each end.
constexpr float kGrain = 8.0f;
constexpr float kStrokeDark = 35.0f;
constexpr float kStrokeHalfWidth = 0.004f;
constexpr float kStrokeTaper = 0.25f;

// A number in [0, 1) made of `a` and `b`, the same each time.
float hashed(std::uint32_t a, std::uint32_t b) {
    std::uint32_t h = (a * 0x8DA6B343U) ^ (b * 0xD8163841U);
    h ^= h >> 15U;
    h *= 0x2C1B3C6DU;
    h ^= h >> 12U;
    return static_cast<float>(h & 0xFFFFFFU) / static_cast<float>(0x1000000U);
}

// The parchment's tint and the ink of the face.
constexpr std::array<float, 3> kParchment{1.0f, 232.0f / 255.0f, 178.0f / 255.0f};
constexpr core::Rgba8 kInk{.r = 78, .g = 46, .b = 20, .a = 255};
constexpr core::Rgba8 kLines{.r = 90, .g = 62, .b = 34, .a = 255};

// The hour numerals: how tall, and how far out their middles are (shares of
// the face's radius).
constexpr float kNumeralHeight = 0.15f;
constexpr float kNumeralRadius = 0.77f;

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

// The Roman numerals of the face, drawn as a clock's: in units of their
// height (x to the right, y down from the top), each letter convex pieces
// (corners in order) and its width; a thick stroke, a thin one and serifs.
constexpr float kThick = 0.17f;
constexpr float kThin = 0.07f;
constexpr float kSerif = 0.07f; // how far a serif reaches past its stroke, and how tall it is
constexpr float kGap = 0.06f;   // between letters

struct Letter {
    std::vector<std::vector<Vec2>> pieces;
    float width = 0.0f;
};

// A stroke from (x0 at the top, x1 at the bottom), `width` across, with a
// serif at its top and one at its bottom.
void stroke(Letter& letter, float x0, float x1, float width) {
    letter.pieces.push_back({Vec2(x0, 0.0f), Vec2(x0 + width, 0.0f), Vec2(x1 + width, 1.0f), Vec2(x1, 1.0f)});
}

void serifs(Letter& letter, float x0, float x1, bool top, bool bottom) {
    if (top) {
        letter.pieces.push_back({Vec2(x0 - kSerif, 0.0f), Vec2(x1 + kSerif, 0.0f), Vec2(x1 + kSerif, kSerif),
                                 Vec2(x0 - kSerif, kSerif)});
    }
    if (bottom) {
        letter.pieces.push_back({Vec2(x0 - kSerif, 1.0f - kSerif), Vec2(x1 + kSerif, 1.0f - kSerif),
                                 Vec2(x1 + kSerif, 1.0f), Vec2(x0 - kSerif, 1.0f)});
    }
}

Letter romanLetter(char c) {
    Letter letter;
    constexpr float kV = 0.62f; // the width of a V and an X
    if (c == 'I') {
        stroke(letter, kSerif, kSerif, kThick);
        serifs(letter, kSerif, kSerif + kThick, true, true);
        letter.width = kThick + (2.0f * kSerif);
    } else if (c == 'V') {
        const float mid = kV / 2.0f;
        stroke(letter, kSerif, mid - (kThick / 2.0f), kThick);
        stroke(letter, kV - kThin - kSerif, mid - (kThin / 2.0f), kThin);
        serifs(letter, kSerif, kSerif + kThick, true, false);
        serifs(letter, kV - kThin - kSerif, kV - kSerif, true, false);
        letter.width = kV;
    } else if (c == 'X') {
        stroke(letter, kSerif, kV - kThick - kSerif, kThick);
        stroke(letter, kV - kThin - kSerif, kSerif, kThin);
        serifs(letter, kSerif, kSerif + kThick, true, false);
        serifs(letter, kV - kThin - kSerif, kV - kSerif, true, false);
        serifs(letter, kV - kThick - kSerif, kV - kSerif, false, true);
        serifs(letter, kSerif, kSerif + kThin, false, true);
        letter.width = kV;
    }
    return letter;
}

// Whether `point` is in the convex `piece`.
bool inPiece(const std::vector<Vec2>& piece, Vec2 point) {
    float sign = 0.0f;
    for (std::size_t i = 0; i < piece.size(); ++i) {
        const Vec2 a = piece[i];
        const Vec2 b = piece[(i + 1) % piece.size()];
        const float cross = ((b.x - a.x) * (point.y - a.y)) - ((b.y - a.y) * (point.x - a.x));
        if (cross * sign < 0.0f) {
            return false;
        }
        sign = cross != 0.0f ? cross : sign;
    }
    return true;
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
    // The steps of its pixels smoothed: twice doubled by Scale2x (a pixel's
    // quarter takes its neighbours' ink where two of them that meet agree and
    // the other two do not), which turns a staircase into a slope and keeps
    // the strokes as thick.
    std::vector<u8> fine = line;
    int fineWidth = lineWidth;
    int fineHeight = lineHeight;
    for (int pass = 0; pass < 2; ++pass) {
        std::vector<u8> doubled(fine.size() * 4, 0);
        const auto at = [&](int px, int py) -> u8 {
            if (px < 0 || py < 0 || px >= fineWidth || py >= fineHeight) {
                return 0; // past the line, no ink
            }
            return fine[(static_cast<std::size_t>(py) * static_cast<std::size_t>(fineWidth)) +
                        static_cast<std::size_t>(px)];
        };
        const auto set = [&](int px, int py, u8 v) {
            doubled[(static_cast<std::size_t>(py) * static_cast<std::size_t>(fineWidth) * 2) +
                    static_cast<std::size_t>(px)] = v;
        };
        for (int py = 0; py < fineHeight; ++py) {
            for (int px = 0; px < fineWidth; ++px) {
                const u8 p = at(px, py);
                const u8 a = at(px, py - 1);
                const u8 b = at(px + 1, py);
                const u8 c = at(px - 1, py);
                const u8 d = at(px, py + 1);
                set(2 * px, 2 * py, (c == a && c != d && a != b) ? a : p);
                set((2 * px) + 1, 2 * py, (a == b && a != c && b != d) ? b : p);
                set(2 * px, (2 * py) + 1, (d == c && d != b && c != a) ? c : p);
                set((2 * px) + 1, (2 * py) + 1, (b == d && b != a && d != c) ? d : p);
            }
        }
        fine = std::move(doubled);
        fineWidth *= 2;
        fineHeight *= 2;
    }
    const float fineScale = static_cast<float>(fineWidth) / static_cast<float>(lineWidth);
    // Then blurred (a Gaussian about a pixel of the font wide): the level of
    // half its ink is a smooth outline, without the waves the slopes of
    // Scale2x leave where a stroke climbs slowly.
    constexpr float kBlur = 0.9f; // of the font's pixels
    const float sigma = kBlur * fineScale;
    const int reach = static_cast<int>(std::ceil(3.0f * sigma));
    std::vector<float> kernel(static_cast<std::size_t>((2 * reach) + 1));
    float total = 0.0f;
    for (int i = -reach; i <= reach; ++i) {
        const float v = std::exp(-0.5f * static_cast<float>(i * i) / (sigma * sigma));
        const int place = i + reach;
        kernel[static_cast<std::size_t>(place)] = v;
        total += v;
    }
    for (auto& v : kernel) {
        v /= total;
    }
    const int blurWidth = fineWidth + (2 * reach);
    const int blurHeight = fineHeight + (2 * reach);
    const auto index = [](int px, int py, int w) {
        return (static_cast<std::size_t>(py) * static_cast<std::size_t>(w)) + static_cast<std::size_t>(px);
    };
    std::vector<float> across(static_cast<std::size_t>(blurWidth) * static_cast<std::size_t>(fineHeight),
                              0.0f);
    for (int py = 0; py < fineHeight; ++py) {
        for (int px = 0; px < fineWidth; ++px) {
            if (fine[index(px, py, fineWidth)] == 0) {
                continue;
            }
            for (int i = 0; i <= 2 * reach; ++i) {
                across[index(px + i, py, blurWidth)] += kernel[static_cast<std::size_t>(i)];
            }
        }
    }
    std::vector<float> blurred(static_cast<std::size_t>(blurWidth) * static_cast<std::size_t>(blurHeight),
                               0.0f);
    for (int py = 0; py < fineHeight; ++py) {
        for (int px = 0; px < blurWidth; ++px) {
            const float v = across[index(px, py, blurWidth)];
            if (v == 0.0f) {
                continue;
            }
            for (int i = 0; i <= 2 * reach; ++i) {
                blurred[index(px, py + i, blurWidth)] += v * kernel[static_cast<std::size_t>(i)];
            }
        }
    }
    // Scaled, each pixel the share of its 4 x 4 samples that fall on ink:
    // where the blurred ink, taken linearly between its pixels' centres, is
    // at least half.
    const auto inkAt = [&](float fx, float fy) {
        const float cx = (fx * fineScale) - 0.5f + static_cast<float>(reach);
        const float cy = (fy * fineScale) - 0.5f + static_cast<float>(reach);
        const int x0 = static_cast<int>(std::floor(cx));
        const int y0 = static_cast<int>(std::floor(cy));
        const float tx = cx - static_cast<float>(x0);
        const float ty = cy - static_cast<float>(y0);
        const auto at = [&](int px, int py) {
            if (px < 0 || py < 0 || px >= blurWidth || py >= blurHeight) {
                return 0.0f;
            }
            return blurred[index(px, py, blurWidth)];
        };
        const float top = (at(x0, y0) * (1.0f - tx)) + (at(x0 + 1, y0) * tx);
        const float bottom = (at(x0, y0 + 1) * (1.0f - tx)) + (at(x0 + 1, y0 + 1) * tx);
        return (top * (1.0f - ty)) + (bottom * ty);
    };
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
                    const float lx = (static_cast<float>(x2) + ((static_cast<float>(sx) + 0.5f) / kSub)) / k;
                    const float ly = (static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSub)) / k;
                    if (inkAt(lx, ly) >= 0.5f) {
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

core::Image steeled(const core::Image& picture) {
    // A light, cool grey of polished steel: its own lightness is 1.
    constexpr float kRed = 0.90f;
    constexpr float kGreen = 0.99f;
    constexpr float kBlue = 1.14f;
    core::Image out = picture;
    for (auto& pixel : out.pixels()) {
        const float light = (0.299f * static_cast<float>(pixel.r)) + (0.587f * static_cast<float>(pixel.g)) +
                            (0.114f * static_cast<float>(pixel.b));
        const auto channel = [light](float share) {
            return static_cast<std::uint8_t>(std::clamp(std::lround(light * share), 0L, 255L));
        };
        pixel.r = channel(kRed);
        pixel.g = channel(kGreen);
        pixel.b = channel(kBlue);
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

Result<std::vector<ClockStroke>> parseClockStrokes(std::string_view text, std::string_view name) {
    const auto root = nlohmann::json::parse(text, nullptr, /*allow_exceptions=*/false);
    if (!root.is_object() || !root.contains("strokes") || !root["strokes"].is_array()) {
        return makeError(std::format("{}: an object with an array of strokes is required", name));
    }
    std::vector<ClockStroke> strokes;
    const auto& list = root["strokes"];
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto& item = list[i];
        std::array<float, 4> v{};
        bool good = item.is_array() && item.size() == v.size();
        for (std::size_t j = 0; good && j < v.size(); ++j) {
            good = item[j].is_number() && std::abs(item[j].get<float>()) <= 1.0f;
            v[j] = good ? item[j].get<float>() : 0.0f;
        }
        constexpr float kShortest = 0.01f;
        if (!good || std::hypot(v[2] - v[0], v[3] - v[1]) < kShortest) {
            return makeError(std::format("{}: strokes.{}: [x0, y0, x1, y1] within the face, of some length, "
                                         "is required",
                                         name, i));
        }
        strokes.push_back({.from = Vec2(v[0], v[1]), .to = Vec2(v[2], v[3])});
    }
    return strokes;
}

std::string romanNumeral(int value) {
    static constexpr std::array<std::pair<int, std::string_view>, 13> kDigits{{{1000, "M"},
                                                                               {900, "CM"},
                                                                               {500, "D"},
                                                                               {400, "CD"},
                                                                               {100, "C"},
                                                                               {90, "XC"},
                                                                               {50, "L"},
                                                                               {40, "XL"},
                                                                               {10, "X"},
                                                                               {9, "IX"},
                                                                               {5, "V"},
                                                                               {4, "IV"},
                                                                               {1, "I"}}};
    std::string out;
    for (const auto& [amount, digits] : kDigits) {
        while (value >= amount) {
            out += digits;
            value -= amount;
        }
    }
    return out;
}

core::Image clockFace(const core::Image& engraving, const std::vector<ClockStroke>& strokes, u32 size) {
    // Paper of the engraving's mean colour with a grain of its pixel size,
    // the strokes engraved on it, the medallion cut out over it with its disc
    // under the moon; softened and tinted as paper.
    core::Image face(size, size);
    const float half = static_cast<float>(size) / 2.0f;
    const float k = kDiscR / (kClockMoonRadius * kDiscOverMoon * half); // its pixels to the face's
    const float moonY = half - (kClockMoonAbove * half);
    std::array<float, 3> mean{};
    for (const auto& pixel : engraving.pixels()) {
        mean[0] += static_cast<float>(pixel.r);
        mean[1] += static_cast<float>(pixel.g);
        mean[2] += static_cast<float>(pixel.b);
    }
    const auto count = static_cast<float>(std::max<std::size_t>(1, engraving.pixels().size()));
    for (auto& channel : mean) {
        channel /= count;
    }
    // How dark the strokes make each pixel (0 to 1).
    std::vector<float> ink(static_cast<std::size_t>(size) * size, 0.0f);
    const float halfWidth = kStrokeHalfWidth * half;
    for (std::size_t i = 0; i < strokes.size(); ++i) {
        const Vec2 from = (strokes[i].from + 1.0f) * half;
        const Vec2 to = (strokes[i].to + 1.0f) * half;
        const float length = std::hypot(to.x - from.x, to.y - from.y);
        const Vec2 along = (to - from) / length;
        const float strength = 0.6f + (0.4f * hashed(static_cast<std::uint32_t>(i), 7U));
        const auto first = [&](float a, float b) {
            return std::clamp(static_cast<int>(std::floor(std::min(a, b) - halfWidth)) - 1, 0,
                              static_cast<int>(size));
        };
        const auto last = [&](float a, float b) {
            return std::clamp(static_cast<int>(std::ceil(std::max(a, b) + halfWidth)) + 1, 0,
                              static_cast<int>(size));
        };
        for (int y = first(from.y, to.y); y < last(from.y, to.y); ++y) {
            for (int x = first(from.x, to.x); x < last(from.x, to.x); ++x) {
                const float px = static_cast<float>(x) + 0.5f - from.x;
                const float py = static_cast<float>(y) + 0.5f - from.y;
                const float t = (px * along.x) + (py * along.y);
                if (t < 0.0f || t > length) {
                    continue;
                }
                const float off = std::abs((-px * along.y) + (py * along.x));
                const float end = std::min(t, length - t) / (kStrokeTaper * length);
                const float width = halfWidth * std::min(1.0f, end);
                const float cover = std::clamp(1.0f - (off - width), 0.0f, 1.0f);
                auto& dark = ink[(static_cast<std::size_t>(y) * size) + static_cast<std::size_t>(x)];
                dark = std::max(dark, cover * strength);
            }
        }
    }
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            const float ex = kDiscX + ((static_cast<float>(x) + 0.5f - half) * k);
            const float ey = kDiscY + ((static_cast<float>(y) + 0.5f - moonY) * k);
            const float grain =
                kGrain * ((2.0f * hashed(static_cast<std::uint32_t>(std::floor(ex) + 4096.0f),
                                         static_cast<std::uint32_t>(std::floor(ey) + 4096.0f))) -
                          1.0f);
            const float dark = kStrokeDark * ink[(static_cast<std::size_t>(y) * size) + x];
            const float oval =
                std::hypot((ex - kMedallionX) / kMedallionRX, (ey - kMedallionY) / kMedallionRY);
            const float medallion = std::clamp((1.0f - oval) / kMedallionFade, 0.0f, 1.0f);
            const auto picture = sampleAt(engraving, ex, ey);
            std::array<float, 3> c{};
            for (std::size_t i = 0; i < 3; ++i) {
                const float paper = mean[i] + grain - dark;
                c[i] = paper + ((picture[i] - paper) * medallion);
            }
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
    // The hours in Roman numerals as a clock's, their feet towards the middle.
    const float tall = r * kNumeralHeight;
    for (int h = 1; h <= 12; ++h) {
        std::vector<std::pair<Letter, float>> letters; // each and where it starts
        float width = 0.0f;
        for (const char c : romanNumeral(h)) {
            auto letter = romanLetter(c);
            const float w = letter.width;
            letters.emplace_back(std::move(letter), width);
            width += w + kGap;
        }
        width -= kGap;
        const float angle = static_cast<float>(h) * kPi / 6.0f;
        const float along = std::sin(angle);
        const float up = -std::cos(angle);
        const float cx = r + (along * r * kNumeralRadius);
        const float cy = r + (up * r * kNumeralRadius);
        const float reach = (std::hypot(width, 1.0f) * tall / 2.0f) + 2.0f;
        const auto box = [&](float c) {
            return std::pair{std::clamp(static_cast<int>(std::floor(c - reach)), 0, static_cast<int>(size)),
                             std::clamp(static_cast<int>(std::ceil(c + reach)), 0, static_cast<int>(size))};
        };
        const auto [left, right] = box(cx);
        const auto [top, bottom] = box(cy);
        for (int y = top; y < bottom; ++y) {
            for (int x = left; x < right; ++x) {
                const float share =
                    coverage(static_cast<float>(x), static_cast<float>(y), cx, cy, [&](float px, float py) {
                        // Into the numeral's own units: its x along the
                        // rim, its y from its top (outwards) down.
                        const float lx = ((px * -up) + (py * along)) / tall;
                        const float ly = ((px * along) + (py * up)) / -tall;
                        const Vec2 at(lx + (width / 2.0f), ly + 0.5f);
                        for (const auto& [letter, from] : letters) {
                            for (const auto& piece : letter.pieces) {
                                if (inPiece(piece, at - Vec2(from, 0.0f))) {
                                    return true;
                                }
                            }
                        }
                        return false;
                    });
                if (share > 0.0f) {
                    tint(face.at(static_cast<u32>(x), static_cast<u32>(y)), kInk, share);
                }
            }
        }
    }
    return face;
}

core::Image handCover(u32 size, const core::Image& silhouette, float length) {
    core::Image out(size, size);
    std::ranges::fill(out.pixels(), core::Rgba8{.r = 255, .g = 255, .b = 255, .a = 0});
    // The silhouette's hub and its length in its own pixels, and its pixels
    // to ours.
    const auto sw = static_cast<int>(silhouette.width());
    const auto sh = static_cast<int>(silhouette.height());
    const float hubX = static_cast<float>(sw) / 2.0f;
    const float hubY = static_cast<float>(sh) - hubX;
    if (sw == 0 || hubY <= 0.0f || length <= 0.0f) {
        return out;
    }
    const float scale = length / hubY;
    // The cover of the silhouette at (sx, sy) of its pixels, bilinear.
    const auto coverAt = [&](float sx, float sy) {
        const float fx = sx - 0.5f;
        const float fy = sy - 0.5f;
        const int x0 = static_cast<int>(std::floor(fx));
        const int y0 = static_cast<int>(std::floor(fy));
        const float tx = fx - static_cast<float>(x0);
        const float ty = fy - static_cast<float>(y0);
        const auto a = [&](int px, int py) {
            if (px < 0 || py < 0 || px >= sw || py >= sh) {
                return 0.0f;
            }
            return static_cast<float>(silhouette.at(static_cast<u32>(px), static_cast<u32>(py)).a);
        };
        const float top = (a(x0, y0) * (1.0f - tx)) + (a(x0 + 1, y0) * tx);
        const float bottom = (a(x0, y0 + 1) * (1.0f - tx)) + (a(x0 + 1, y0 + 1) * tx);
        return (top * (1.0f - ty)) + (bottom * ty);
    };
    // The hand pointing up from the middle, each pixel the mean of 4 x 4
    // samples. Only the silhouette's box is worked out, a pixel round it.
    constexpr int kSamples = 4;
    const float c = static_cast<float>(size) / 2.0f;
    const auto n = static_cast<int>(size);
    const auto pixel = [&](float value) { return static_cast<int>(std::floor(c + (value * scale))); };
    const int left = std::clamp(pixel(-hubX) - 1, 0, n);
    const int right = std::clamp(pixel(static_cast<float>(sw) - hubX) + 2, 0, n);
    const int top = std::clamp(pixel(-hubY) - 1, 0, n);
    const int bottom = std::clamp(pixel(static_cast<float>(sh) - hubY) + 2, 0, n);
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) {
            float sum = 0.0f;
            for (int sy = 0; sy < kSamples; ++sy) {
                for (int sx = 0; sx < kSamples; ++sx) {
                    const float dx = static_cast<float>(x) + ((static_cast<float>(sx) + 0.5f) / kSamples) - c;
                    const float dy = static_cast<float>(y) + ((static_cast<float>(sy) + 0.5f) / kSamples) - c;
                    sum += coverAt(hubX + (dx / scale), hubY + (dy / scale));
                }
            }
            out.at(static_cast<u32>(x), static_cast<u32>(y)).a =
                static_cast<u8>(std::lround(std::clamp(sum / (kSamples * kSamples), 0.0f, kOpaque)));
        }
    }
    return out;
}

} // namespace mm6r::ui
