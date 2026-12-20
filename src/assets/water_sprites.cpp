#include "mm6r/assets/water_sprites.h"

#include <algorithm>
#include <cmath>

namespace mm6r::assets {

namespace {

// The rows above the surf may change this share of their opaque pixels at
// most (a few drops of spray on the rock).
constexpr double kStillAbove = 0.15;

bool sameSize(std::span<const core::Image> frames) {
    for (const auto& frame : frames) {
        if (frame.width() != frames.front().width() || frame.height() != frames.front().height()) {
            return false;
        }
    }
    return !frames.empty() && !frames.front().empty();
}

bool opaque(const core::Rgba8& pixel) {
    return pixel.a >= 128;
}

// Whether the pixel (`x`, `y`) is seen in any of `frames` and differs among them.
bool changing(std::span<const core::Image> frames, u32 x, u32 y) {
    const auto& first = frames.front().at(x, y);
    bool seen = opaque(first);
    bool differs = false;
    for (const auto& frame : frames.subspan(1)) {
        const auto& pixel = frame.at(x, y);
        seen = seen || opaque(pixel);
        differs = differs || pixel != first;
    }
    return seen && differs;
}

bool seenAnywhere(std::span<const core::Image> frames, u32 x, u32 y) {
    for (const auto& frame : frames) {
        if (opaque(frame.at(x, y))) {
            return true;
        }
    }
    return false;
}

// The width from the first unchanging opaque pixel of row `y` to its last; 0
// for none.
u32 stillWidth(std::span<const core::Image> frames, u32 y) {
    u32 first = 0;
    u32 last = 0;
    bool any = false;
    for (u32 x = 0; x < frames.front().width(); ++x) {
        if (opaque(frames.front().at(x, y)) && !changing(frames, x, y)) {
            if (!any) {
                first = x;
            }
            last = x;
            any = true;
        }
    }
    return any ? last - first + 1 : 0;
}

bool alike(std::span<const core::Image> frames) {
    for (const auto& frame : frames.subspan(1)) {
        if (frame.pixels() != frames.front().pixels()) {
            return false;
        }
    }
    return true;
}

} // namespace

std::optional<u32> surfLine(std::span<const core::Image> frames) {
    if (frames.size() < 2 || !sameSize(frames) || alike(frames)) {
        return std::nullopt;
    }
    const core::Image& first = frames.front();
    std::size_t aboveSeen = 0;
    std::size_t aboveChanging = 0;
    for (u32 y = 0; y < first.height(); ++y) {
        std::size_t seen = 0;
        std::size_t changes = 0;
        for (u32 x = 0; x < first.width(); ++x) {
            if (seenAnywhere(frames, x, y)) {
                ++seen;
                changes += changing(frames, x, y) ? 1 : 0;
            }
        }
        if (seen > 0 && 2 * changes >= seen) {
            const bool still =
                static_cast<double>(aboveChanging) <= kStillAbove * static_cast<double>(aboveSeen);
            if (!still || 2 * y < first.height()) {
                return std::nullopt;
            }
            return y;
        }
        aboveSeen += seen;
        aboveChanging += changes;
    }
    return std::nullopt;
}

core::Image withoutSurf(const core::Image& frame, std::span<const core::Image> frames) {
    core::Image out = frame;
    if (!sameSize(frames) || frame.width() != frames.front().width() ||
        frame.height() != frames.front().height()) {
        return out;
    }
    for (u32 y = 0; y < frame.height(); ++y) {
        for (u32 x = 0; x < frame.width(); ++x) {
            if (changing(frames, x, y)) {
                out.at(x, y).a = 0;
            }
        }
    }
    return out;
}

core::Image withFallingWater(const core::Image& frame, std::span<const core::Image> frames) {
    core::Image out = frame;
    if (!sameSize(frames) || frame.width() != frames.front().width() ||
        frame.height() != frames.front().height()) {
        return out;
    }
    for (u32 y = 0; y < frame.height(); ++y) {
        for (u32 x = 0; x < frame.width(); ++x) {
            if (opaque(out.at(x, y)) && changing(frames, x, y)) {
                out.at(x, y).a = kFallingWaterAlpha;
            }
        }
    }
    return out;
}

std::optional<float> fallRadius(std::span<const core::Image> frames, float scale) {
    if (frames.size() < 2 || !sameSize(frames) || alike(frames)) {
        return std::nullopt;
    }
    const u32 height = frames.front().height();
    const u32 from = height - std::max<u32>(1, height / 10);
    u32 least = frames.front().width();
    u32 most = 0;
    for (u32 y = from; y < height; ++y) {
        for (u32 x = 0; x < frames.front().width(); ++x) {
            if (changing(frames, x, y)) {
                least = std::min(least, x);
                most = std::max(most, x);
            }
        }
    }
    if (least > most) {
        return std::nullopt;
    }
    return 0.5f * static_cast<float>(most - least + 1) * scale;
}

std::optional<u32> keelLine(const core::Image& picture) {
    const u32 height = picture.height();
    std::vector<u32> span(height, 0);
    u32 widest = 0;
    std::optional<u32> lowest;
    for (u32 y = 0; y < height; ++y) {
        u32 least = picture.width();
        u32 most = 0;
        for (u32 x = 0; x < picture.width(); ++x) {
            if (opaque(picture.at(x, y))) {
                least = std::min(least, x);
                most = std::max(most, x);
            }
        }
        if (least <= most) {
            span[y] = most - least + 1;
            widest = std::max(widest, span[y]);
            lowest = y;
        }
    }
    if (!lowest) {
        return std::nullopt;
    }
    const u32 upright = std::max<u32>(2, widest / 25);
    for (u32 y = *lowest; y > 0; --y) {
        if (span[y - 1] <= span[y] + upright) {
            return y;
        }
    }
    return *lowest;
}

std::optional<InWater> standInWater(std::span<const core::Image> frames, float scale) {
    if (!sameSize(frames)) {
        return std::nullopt;
    }
    const u32 height = frames.front().height();
    InWater in;
    const auto surf = surfLine(frames);
    if (!surf) {
        if (frames.empty()) {
            return std::nullopt;
        }
        const auto keel = keelLine(frames.front());
        if (!keel) {
            return std::nullopt;
        }
        in.sink = static_cast<float>(height - 1 - *keel) * scale;
        return in;
    }
    const u32 line = *surf;
    in.surf = true;
    in.sink = static_cast<float>(height - line) * scale;
    for (u32 y = line + 1; y-- > 0;) {
        if (const u32 wide = stillWidth(frames, y); wide > 0) {
            in.radius = 0.5f * static_cast<float>(wide) * scale;
            break;
        }
    }
    return in;
}

} // namespace mm6r::assets
