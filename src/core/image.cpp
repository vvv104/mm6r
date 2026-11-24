#include "mm6r/core/image.h"

#include <algorithm>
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
    const auto width = static_cast<int>(image.width());
    const auto height = static_cast<int>(image.height());
    // Whether a pixel's colour is its own or already given.
    std::vector<bool> known(image.pixels().size());
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            known[(static_cast<std::size_t>(y) * image.width()) + static_cast<std::size_t>(x)] =
                image.at(static_cast<u32>(x), static_cast<u32>(y)).a != 0;
        }
    }
    for (int pass = 0; pass < passes; ++pass) {
        std::vector<std::pair<std::size_t, Rgba8>> given;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const auto at = (static_cast<std::size_t>(y) * image.width()) + static_cast<std::size_t>(x);
                if (known[at]) {
                    continue;
                }
                int r = 0;
                int g = 0;
                int b = 0;
                int count = 0;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = x + dx;
                        const int ny = y + dy;
                        if (nx < 0 || ny < 0 || nx >= width || ny >= height) {
                            continue;
                        }
                        const auto n =
                            (static_cast<std::size_t>(ny) * image.width()) + static_cast<std::size_t>(nx);
                        if (!known[n]) {
                            continue;
                        }
                        const auto& c = image.at(static_cast<u32>(nx), static_cast<u32>(ny));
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
            image.at(static_cast<u32>(at % image.width()), static_cast<u32>(at / image.width())) = colour;
            known[at] = true;
        }
    }
}

} // namespace mm6r::core
