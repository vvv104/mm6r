#include "mm6r/core/image.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

namespace mm6r::core {

Image downsample(const Image& image) {
    if (image.empty()) {
        return {};
    }
    const u32 width = std::max<u32>(image.width() / 2, 1);
    const u32 height = std::max<u32>(image.height() / 2, 1);
    Image half(width, height);
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            u32 r = 0;
            u32 g = 0;
            u32 b = 0;
            u32 alpha = 0;
            u32 opaque = 0;
            u32 count = 0;
            for (u32 sy = 2 * y; sy < std::min((2 * y) + 2, image.height()); ++sy) {
                for (u32 sx = 2 * x; sx < std::min((2 * x) + 2, image.width()); ++sx) {
                    const Rgba8& p = image.at(sx, sy);
                    alpha += p.a;
                    ++count;
                    if (p.a != 0) {
                        r += p.r;
                        g += p.g;
                        b += p.b;
                        ++opaque;
                    }
                }
            }
            Rgba8& out = half.at(x, y);
            if (opaque != 0) {
                out.r = static_cast<u8>((r + (opaque / 2)) / opaque);
                out.g = static_cast<u8>((g + (opaque / 2)) / opaque);
                out.b = static_cast<u8>((b + (opaque / 2)) / opaque);
            }
            out.a = static_cast<u8>((alpha + (count / 2)) / count);
        }
    }
    return half;
}

void bleedIntoTransparent(Image& image, int passes) {
    const auto width = static_cast<std::size_t>(image.width());
    const auto height = static_cast<std::size_t>(image.height());
    auto& pixels = image.pixels();
    // Whether a pixel's colour is its own or already given; the rows are
    // walked by index, the loading of every picture of the interface waits
    // for it.
    std::vector<std::uint8_t> known(pixels.size());
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        known[i] = pixels[i].a != 0 ? 1 : 0;
    }
    std::vector<std::pair<std::size_t, Rgba8>> given;
    for (int pass = 0; pass < passes; ++pass) {
        given.clear();
        for (std::size_t y = 0; y < height; ++y) {
            const std::size_t top = y > 0 ? y - 1 : y;
            const std::size_t bottom = y + 1 < height ? y + 1 : y;
            for (std::size_t x = 0; x < width; ++x) {
                const auto at = (y * width) + x;
                if (known[at] != 0) {
                    continue;
                }
                const std::size_t left = x > 0 ? x - 1 : x;
                const std::size_t right = x + 1 < width ? x + 1 : x;
                int r = 0;
                int g = 0;
                int b = 0;
                int count = 0;
                for (std::size_t ny = top; ny <= bottom; ++ny) {
                    for (std::size_t nx = left; nx <= right; ++nx) {
                        const auto n = (ny * width) + nx;
                        if (known[n] == 0) {
                            continue;
                        }
                        const auto& c = pixels[n];
                        r += c.r;
                        g += c.g;
                        b += c.b;
                        ++count;
                    }
                }
                if (count > 0) {
                    given.emplace_back(at, Rgba8{.r = static_cast<u8>(r / count),
                                                 .g = static_cast<u8>(g / count),
                                                 .b = static_cast<u8>(b / count),
                                                 .a = 0});
                }
            }
        }
        if (given.empty()) {
            break;
        }
        for (const auto& [at, colour] : given) {
            pixels[at] = colour;
            known[at] = 1;
        }
    }
}

void drawOver(Image& dst, const Image& src, i64 x, i64 y) {
    constexpr float kOpaque = 255.0f;
    for (u32 sy = 0; sy < src.height(); ++sy) {
        const i64 dy = y + sy;
        if (dy < 0 || std::cmp_greater_equal(dy, dst.height())) {
            continue;
        }
        for (u32 sx = 0; sx < src.width(); ++sx) {
            const i64 dx = x + sx;
            const Rgba8& s = src.at(sx, sy);
            if (dx < 0 || std::cmp_greater_equal(dx, dst.width()) || s.a == 0) {
                continue;
            }
            Rgba8& d = dst.at(static_cast<u32>(dx), static_cast<u32>(dy));
            const float a = static_cast<float>(s.a) / kOpaque;
            const float under = static_cast<float>(d.a) / kOpaque * (1.0f - a);
            const float out = a + under;
            const auto mix = [&](u8 top, u8 bottom) {
                return static_cast<u8>(std::lround(
                    ((static_cast<float>(top) * a) + (static_cast<float>(bottom) * under)) / out));
            };
            d = {.r = mix(s.r, d.r),
                 .g = mix(s.g, d.g),
                 .b = mix(s.b, d.b),
                 .a = static_cast<u8>(std::lround(out * kOpaque))};
        }
    }
}

Image middleShrunk(const Image& image, u32 width, u32 height) {
    width = std::max<u32>(width, 1);
    height = std::max<u32>(height, 1);
    if (image.empty()) {
        return {width, height};
    }
    // As wide as the shape lets all its height be, else all its width.
    const u64 wideAll = u64{image.height()} * width / height;
    const u32 cutWidth =
        wideAll <= image.width() ? static_cast<u32>(std::max<u64>(wideAll, 1)) : image.width();
    const u32 cutHeight =
        wideAll <= image.width()
            ? image.height()
            : static_cast<u32>(std::clamp<u64>(u64{image.width()} * height / width, 1, image.height()));
    const u32 left = (image.width() - cutWidth) / 2;
    const u32 top = (image.height() - cutHeight) / 2;
    Image cut(cutWidth, cutHeight);
    for (u32 y = 0; y < cutHeight; ++y) {
        for (u32 x = 0; x < cutWidth; ++x) {
            cut.at(x, y) = image.at(left + x, top + y);
        }
    }
    return shrunk(cut, width, height);
}

Image shrunk(const Image& image, u32 width, u32 height) {
    width = std::max<u32>(width, 1);
    height = std::max<u32>(height, 1);
    Image out(width, height);
    if (image.empty()) {
        return out;
    }
    const double kx = static_cast<double>(image.width()) / width;
    const double ky = static_cast<double>(image.height()) / height;
    // How much of source pixel `i` the span [from, to) covers.
    const auto share = [](u32 i, double from, double to) {
        return std::max(0.0, std::min<double>(i + 1, to) - std::max<double>(i, from));
    };
    for (u32 y = 0; y < height; ++y) {
        const double top = y * ky;
        const double bottom = (y + 1) * ky;
        for (u32 x = 0; x < width; ++x) {
            const double left = x * kx;
            const double right = (x + 1) * kx;
            double r = 0.0;
            double g = 0.0;
            double b = 0.0;
            double alpha = 0.0;
            double area = 0.0;
            const auto lastY = std::min(image.height(), static_cast<u32>(std::ceil(bottom)));
            const auto lastX = std::min(image.width(), static_cast<u32>(std::ceil(right)));
            for (auto sy = static_cast<u32>(top); sy < lastY; ++sy) {
                const double h = share(sy, top, bottom);
                for (auto sx = static_cast<u32>(left); sx < lastX; ++sx) {
                    const double w = share(sx, left, right) * h;
                    const Rgba8& p = image.at(sx, sy);
                    const double weight = w * p.a;
                    r += p.r * weight;
                    g += p.g * weight;
                    b += p.b * weight;
                    alpha += weight;
                    area += w;
                }
            }
            Rgba8& o = out.at(x, y);
            if (alpha > 0.0) {
                o.r = static_cast<u8>(std::lround(r / alpha));
                o.g = static_cast<u8>(std::lround(g / alpha));
                o.b = static_cast<u8>(std::lround(b / alpha));
            }
            o.a = area > 0.0 ? static_cast<u8>(std::lround(alpha / area)) : 0;
        }
    }
    return out;
}

Image rotated(const Image& image, float degrees) {
    if (image.empty()) {
        return {};
    }
    constexpr double kDegree = std::numbers::pi / 180.0;
    const double c = std::cos(degrees * kDegree);
    const double s = std::sin(degrees * kDegree);
    const double w = image.width();
    const double h = image.height();
    const auto width = static_cast<u32>(std::max(1L, std::lround((std::abs(c) * w) + (std::abs(s) * h))));
    const auto height = static_cast<u32>(std::max(1L, std::lround((std::abs(s) * w) + (std::abs(c) * h))));
    Image out(width, height);
    const auto at = [&](i64 x, i64 y) {
        return x < 0 || y < 0 || std::cmp_greater_equal(x, image.width()) ||
                       std::cmp_greater_equal(y, image.height())
                   ? Rgba8{}
                   : image.at(static_cast<u32>(x), static_cast<u32>(y));
    };
    for (u32 y = 0; y < height; ++y) {
        for (u32 x = 0; x < width; ++x) {
            // Back from the turned picture's pixel to the source's.
            const double dx = x + 0.5 - (width / 2.0);
            const double dy = y + 0.5 - (height / 2.0);
            const double sx = (c * dx) + (s * dy) + (w / 2.0) - 0.5;
            const double sy = (-s * dx) + (c * dy) + (h / 2.0) - 0.5;
            const auto x0 = static_cast<i64>(std::floor(sx));
            const auto y0 = static_cast<i64>(std::floor(sy));
            const double tx = sx - static_cast<double>(x0);
            const double ty = sy - static_cast<double>(y0);
            double r = 0.0;
            double g = 0.0;
            double b = 0.0;
            double alpha = 0.0;
            for (const auto& [px, py, weight] :
                 {std::tuple{x0, y0, (1 - tx) * (1 - ty)}, std::tuple{x0 + 1, y0, tx * (1 - ty)},
                  std::tuple{x0, y0 + 1, (1 - tx) * ty}, std::tuple{x0 + 1, y0 + 1, tx * ty}}) {
                const Rgba8 p = at(px, py);
                const double a = weight * p.a;
                r += p.r * a;
                g += p.g * a;
                b += p.b * a;
                alpha += a;
            }
            Rgba8& o = out.at(x, y);
            if (alpha > 0.0) {
                o = {.r = static_cast<u8>(std::lround(r / alpha)),
                     .g = static_cast<u8>(std::lround(g / alpha)),
                     .b = static_cast<u8>(std::lround(b / alpha)),
                     .a = static_cast<u8>(std::lround(alpha))};
            }
        }
    }
    return out;
}

void clearEdge(Image& image, Rgba8 colour) {
    const auto of = [&](const Rgba8& p) {
        return p.a != 0 && p.r == colour.r && p.g == colour.g && p.b == colour.b;
    };
    const auto clear = [&](u32 x, u32 y) {
        // Beside a transparent pixel or the picture's edge.
        for (const auto& [dx, dy] : {std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, -1}, std::pair{0, 1}}) {
            const i64 nx = static_cast<i64>(x) + dx;
            const i64 ny = static_cast<i64>(y) + dy;
            if (nx < 0 || ny < 0 || std::cmp_greater_equal(nx, image.width()) ||
                std::cmp_greater_equal(ny, image.height()) ||
                image.at(static_cast<u32>(nx), static_cast<u32>(ny)).a == 0) {
                return true;
            }
        }
        return false;
    };
    std::vector<std::pair<u32, u32>> todo;
    for (u32 y = 0; y < image.height(); ++y) {
        for (u32 x = 0; x < image.width(); ++x) {
            if (of(image.at(x, y)) && clear(x, y)) {
                todo.emplace_back(x, y);
            }
        }
    }
    while (!todo.empty()) {
        const auto [x, y] = todo.back();
        todo.pop_back();
        if (!of(image.at(x, y))) {
            continue;
        }
        image.at(x, y).a = 0;
        for (const auto& [dx, dy] : {std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, -1}, std::pair{0, 1}}) {
            const i64 nx = static_cast<i64>(x) + dx;
            const i64 ny = static_cast<i64>(y) + dy;
            if (nx >= 0 && ny >= 0 && std::cmp_less(nx, image.width()) && std::cmp_less(ny, image.height()) &&
                of(image.at(static_cast<u32>(nx), static_cast<u32>(ny)))) {
                todo.emplace_back(static_cast<u32>(nx), static_cast<u32>(ny));
            }
        }
    }
}

void clearGround(Image& image, int spread, int darkest, int lightest) {
    const auto grey = [&](const Rgba8& p) {
        const int high = std::max({p.r, p.g, p.b});
        const int low = std::min({p.r, p.g, p.b});
        const int mean = (p.r + p.g + p.b) / 3;
        return p.a != 0 && high - low <= spread && mean >= darkest && mean <= lightest;
    };
    std::vector<std::pair<u32, u32>> todo;
    for (u32 y = 0; y < image.height(); ++y) {
        for (u32 x = 0; x < image.width(); ++x) {
            if ((x == 0 || y == 0 || x + 1 == image.width() || y + 1 == image.height()) &&
                grey(image.at(x, y))) {
                todo.emplace_back(x, y);
            }
        }
    }
    bool cleared = false;
    while (!todo.empty()) {
        const auto [x, y] = todo.back();
        todo.pop_back();
        if (!grey(image.at(x, y))) {
            continue;
        }
        image.at(x, y).a = 0;
        cleared = true;
        for (const auto& [dx, dy] : {std::pair{-1, 0}, std::pair{1, 0}, std::pair{0, -1}, std::pair{0, 1}}) {
            const i64 nx = static_cast<i64>(x) + dx;
            const i64 ny = static_cast<i64>(y) + dy;
            if (nx >= 0 && ny >= 0 && std::cmp_less(nx, image.width()) && std::cmp_less(ny, image.height()) &&
                grey(image.at(static_cast<u32>(nx), static_cast<u32>(ny)))) {
                todo.emplace_back(static_cast<u32>(nx), static_cast<u32>(ny));
            }
        }
    }
    if (cleared) {
        bleedIntoTransparent(image);
    }
}

Image smoothedEdges(const Image& image, u32 factor, float spread) {
    if (factor < 2 || image.empty()) {
        return image;
    }
    const u32 w = image.width() * factor;
    const u32 h = image.height() * factor;
    const auto size = std::size_t{w} * h;
    // Each pixel of the new size from the one it lies in: its coverage, and
    // its colour weighed by it.
    std::vector<float> cover(size);
    std::vector<std::array<float, 3>> colour(size);
    for (u32 y = 0; y < h; ++y) {
        for (u32 x = 0; x < w; ++x) {
            const auto& pixel = image.at(x / factor, y / factor);
            const float a = static_cast<float>(pixel.a) / 255.0f;
            const auto i = (std::size_t{y} * w) + x;
            cover[i] = a;
            colour[i] = {static_cast<float>(pixel.r) * a, static_cast<float>(pixel.g) * a,
                         static_cast<float>(pixel.b) * a};
        }
    }
    // A Gaussian blur, rows then columns, of `spread` pixels of the old size:
    // the steps' corners rounded off.
    const float sigma = std::max(spread, 0.1f) * static_cast<float>(factor);
    const int reach = static_cast<int>(std::ceil(sigma * 2.5f));
    std::vector<float> weights;
    for (int d = -reach; d <= reach; ++d) {
        weights.push_back(std::exp(-static_cast<float>(d * d) / (2.0f * sigma * sigma)));
    }
    const auto blur = [&](auto& values, auto zero, bool rows) {
        auto out = values;
        for (u32 y = 0; y < h; ++y) {
            for (u32 x = 0; x < w; ++x) {
                auto sum = zero;
                float total = 0.0f;
                for (int d = -reach; d <= reach; ++d) {
                    const i64 sx = rows ? i64{x} + d : i64{x};
                    const i64 sy = rows ? i64{y} : i64{y} + d;
                    const int tap = d + reach;
                    const float k = weights[static_cast<std::size_t>(tap)];
                    total += k;
                    if (sx < 0 || sy < 0 || sx >= i64{w} || sy >= i64{h}) {
                        continue;
                    }
                    const auto& v = values[(static_cast<std::size_t>(sy) * w) + static_cast<std::size_t>(sx)];
                    if constexpr (std::is_same_v<decltype(zero), float>) {
                        sum += k * v;
                    } else {
                        for (std::size_t c = 0; c < 3; ++c) {
                            sum[c] += k * v[c];
                        }
                    }
                }
                auto& o = out[(std::size_t{y} * w) + x];
                if constexpr (std::is_same_v<decltype(zero), float>) {
                    o = sum / total;
                } else {
                    for (std::size_t c = 0; c < 3; ++c) {
                        o[c] = sum[c] / total;
                    }
                }
            }
        }
        values = std::move(out);
    };
    auto soft = cover;
    blur(soft, 0.0f, true);
    blur(soft, 0.0f, false);
    auto tint = colour;
    blur(tint, std::array<float, 3>{}, true);
    blur(tint, std::array<float, 3>{}, false);
    Image out(w, h);
    const auto channel = [](float v) { return static_cast<u8>(std::lround(std::clamp(v, 0.0f, 255.0f))); };
    for (std::size_t i = 0; i < size; ++i) {
        // Cut at the half again, the ramp a new pixel wide.
        const float a = std::clamp(((soft[i] - 0.5f) * static_cast<float>(factor) * 0.8f) + 0.5f, 0.0f, 1.0f);
        auto& pixel = out.pixels()[i];
        if (cover[i] > 0.0f) {
            pixel = {.r = channel(colour[i][0] / cover[i]),
                     .g = channel(colour[i][1] / cover[i]),
                     .b = channel(colour[i][2] / cover[i]),
                     .a = channel(a * 255.0f)};
        } else if (soft[i] > 0.0f) {
            pixel = {.r = channel(tint[i][0] / soft[i]),
                     .g = channel(tint[i][1] / soft[i]),
                     .b = channel(tint[i][2] / soft[i]),
                     .a = channel(a * 255.0f)};
        }
    }
    return out;
}

void clearBlack(Image& image) {
    bool cleared = false;
    for (auto& pixel : image.pixels()) {
        if (pixel.r == 0 && pixel.g == 0 && pixel.b == 0) {
            pixel.a = 0;
            cleared = true;
        }
    }
    if (cleared) {
        bleedIntoTransparent(image);
    }
}

} // namespace mm6r::core
