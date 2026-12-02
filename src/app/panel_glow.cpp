#include "mm6r/app/panel_glow.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace mm6r::app {

namespace {

// The groups of dift.bin the exe glimmers the food and the gold with.
constexpr std::array<std::string_view, 2> kGroups{"glow03", "glow05"};
// Ticks (1/128 s) to a unit of the icons' frame times (read from the exe).
constexpr int kTicksPerUnit = 8;
constexpr float kTicksPerSecond = 128.0f;

// How bright a colour is, 0 to 255.
float lightOf(core::Rgba8 colour) {
    constexpr float kRed = 0.3f;
    constexpr float kGreen = 0.59f;
    constexpr float kBlue = 0.11f;
    return (kRed * static_cast<float>(colour.r)) + (kGreen * static_cast<float>(colour.g)) +
           (kBlue * static_cast<float>(colour.b));
}

// The darkest of what `frames` show at pixel `i`, transparent where all are:
// the sparkles only add light (each frame has its own palette, so the same
// stone is not quite the same colour in two of them).
core::Rgba8 darkestAt(std::span<const core::Image> frames, std::size_t i) {
    std::optional<core::Rgba8> darkest;
    for (const auto& frame : frames) {
        const auto colour = frame.pixels()[i];
        if (colour.a != 0 && (!darkest || lightOf(colour) < lightOf(*darkest))) {
            darkest = colour;
        }
    }
    return darkest.value_or(frames.front().pixels()[i]);
}

// How much lighter than the steady picture a pixel of a sparkle is.
constexpr float kSparkleLighter = 40.0f;

bool sameSize(std::span<const core::Image> frames) {
    return !frames.empty() && std::ranges::all_of(frames, [&](const core::Image& frame) {
        return frame.width() == frames.front().width() && frame.height() == frames.front().height();
    });
}

} // namespace

core::Image steadyOf(std::span<const core::Image> frames) {
    if (!sameSize(frames)) {
        return {};
    }
    core::Image out(frames.front().width(), frames.front().height());
    for (std::size_t i = 0; i < out.pixels().size(); ++i) {
        out.pixels()[i] = darkestAt(frames, i);
    }
    return out;
}

core::Image sparklesOf(std::span<const core::Image> frames, std::size_t index) {
    if (!sameSize(frames) || index >= frames.size()) {
        return {};
    }
    const auto& frame = frames[index];
    core::Image out(frame.width(), frame.height());
    for (std::size_t i = 0; i < out.pixels().size(); ++i) {
        auto colour = frame.pixels()[i];
        const auto steady = darkestAt(frames, i);
        const bool sparkle =
            colour.a != 0 && (steady.a == 0 || lightOf(colour) - lightOf(steady) > kSparkleLighter);
        if (!sparkle) {
            colour.a = 0; // left out, its colour kept for the edges
        }
        out.pixels()[i] = colour;
    }
    return out;
}

std::optional<Vec2> middleOf(const core::Image& image, const std::function<bool(core::Rgba8)>& is) {
    u32 left = std::numeric_limits<u32>::max();
    u32 top = std::numeric_limits<u32>::max();
    u32 right = 0;
    u32 bottom = 0;
    bool any = false;
    for (u32 y = 0; y < image.height(); ++y) {
        for (u32 x = 0; x < image.width(); ++x) {
            const auto colour = image.at(x, y);
            if (colour.a != 0 && is(colour)) {
                left = std::min(left, x);
                top = std::min(top, y);
                right = std::max(right, x);
                bottom = std::max(bottom, y);
                any = true;
            }
        }
    }
    if (!any) {
        return std::nullopt;
    }
    return Vec2(static_cast<float>(left + right + 1) / 2.0f, static_cast<float>(top + bottom + 1) / 2.0f);
}

bool appleRed(core::Rgba8 colour) noexcept {
    constexpr int kLeast = 100;
    constexpr int kAbove = 50;
    return colour.r >= kLeast && colour.r >= colour.g + kAbove && colour.r >= colour.b + kAbove;
}

bool coinGold(core::Rgba8 colour) noexcept {
    constexpr int kLeastRed = 150;
    constexpr int kLeastGreen = 100;
    constexpr int kAbove = 60;
    return colour.r >= kLeastRed && colour.g >= kLeastGreen && colour.g >= colour.b + kAbove;
}

std::unique_ptr<PanelGlow> PanelGlow::open(const assets::AssetCatalog& catalog) {
    std::unique_ptr<PanelGlow> glow(new PanelGlow());
    for (std::size_t which = 0; which < kGroups.size(); ++which) {
        const auto group = catalog.iconFrames().group(kGroups.at(which));
        if (group.empty()) {
            return nullptr;
        }
        std::vector<core::Image> pictures;
        for (const auto& frame : group) {
            auto picture = catalog.icon(frame.icon, /*keyIndex0=*/true);
            if (!picture) {
                return nullptr;
            }
            pictures.push_back(std::move(picture).value());
        }
        auto& out = glow->m_glows.at(which);
        const auto steady = steadyOf(pictures);
        const auto middle = middleOf(steady, which == 0 ? appleRed : coinGold);
        if (steady.empty() || !middle) {
            return nullptr;
        }
        out.middle = *middle;
        out.length = group.front().totalTime * kTicksPerUnit;
        for (std::size_t i = 0; i < group.size(); ++i) {
            const auto key = std::format("glimmer:{}:{}", kGroups.at(which), group[i].icon);
            out.frames.emplace_back(catalog.made().get(key, [&] { return sparklesOf(pictures, i); }),
                                    render::Texture::Filter::Linear);
            out.times.push_back(group[i].time * kTicksPerUnit);
        }
    }
    return glow;
}

void PanelGlow::restart(Which which) noexcept {
    m_glows.at(static_cast<std::size_t>(which)).ticks = 0;
}

void PanelGlow::step(float seconds) noexcept {
    const auto ticks = static_cast<int>(std::lround(seconds * kTicksPerSecond));
    for (auto& glow : m_glows) {
        if (glow.ticks < 0) {
            continue;
        }
        glow.ticks += ticks;
        if (glow.ticks >= glow.length) {
            glow.ticks = -1; // once through
        }
    }
}

void PanelGlow::draw(render::Canvas& canvas, Which which, Vec2 middle, float scale) const {
    const auto& glow = m_glows.at(static_cast<std::size_t>(which));
    if (glow.ticks < 0 || glow.frames.empty()) {
        return;
    }
    // The frame `ticks` into the group, each shown its time.
    std::size_t shown = 0;
    int left = glow.ticks;
    while (shown + 1 < glow.frames.size() && left >= glow.times.at(shown)) {
        left -= glow.times.at(shown);
        ++shown;
    }
    const auto& frame = glow.frames.at(shown);
    if (!frame.valid()) {
        return;
    }
    const Vec2 size = Vec2(frame.size()) * scale;
    const std::array<render::Canvas::Quad, 1> quad{{{.position = middle - (glow.middle * scale),
                                                     .size = size,
                                                     .uvMin = Vec2(0.0f),
                                                     .uvMax = Vec2(1.0f)}}};
    canvas.draw(frame, quad);
}

} // namespace mm6r::app
