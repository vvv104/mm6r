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

} // namespace mm6r::core
