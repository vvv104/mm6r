#include "mm6r/core/image.h"

#include <algorithm>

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

} // namespace mm6r::core
