#include "mm6r/app/minimap.h"

#include "mm6r/ui/shapes.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>

namespace mm6r::app {

namespace {

constexpr float kHalfWorld = 32768.0f;
constexpr float kUnitsPerPixel = 128.0f;
// How many pixels of the picture the circle shows across, by zoom, before the
// widest (widestWindow): the second as the original's widest (measured: a
// pixel of the picture an original's pixel), where it starts.
constexpr std::array<int, 2> kWindows{64, 128};
constexpr std::size_t kFirstZoom = 1;
constexpr int kPicture = 512;
// The circle is cut at this many pixels whatever the zoom.
constexpr int kCut = 256;
constexpr u32 kRim = 0xA0A0A0FF;
// Off the map: dark, until the maps around are shown (the edges of maps joined).
constexpr core::Rgba8 kBeyond{.r = 12, .g = 14, .b = 22, .a = 255};

} // namespace

Vec2 overviewPixel(Vec3 position) noexcept {
    return {(position.x + kHalfWorld) / kUnitsPerPixel, (kHalfWorld - position.y) / kUnitsPerPixel};
}

int widestWindow(float edge) noexcept {
    if (edge <= 0.0f || edge >= kHalfWorld) {
        return kPicture;
    }
    return static_cast<int>(std::floor(2.0f * (kHalfWorld - edge) / kUnitsPerPixel));
}

int mapArrow(float yaw) noexcept {
    constexpr float kEighth = std::numbers::pi_v<float> / 4.0f;
    const int step = static_cast<int>(std::lround(yaw / kEighth));
    const int direction = ((step % 8) + 8) % 8; // 0 east, 1 north-east ... 7 south-east
    return direction == 0 ? 8 : direction;
}

Minimap::Minimap(const assets::AssetCatalog& catalog, float edge)
    : m_catalog(&catalog), m_zoom(kFirstZoom), m_windows(kWindows.begin(), kWindows.end()) {
    if (const int widest = widestWindow(edge); widest > m_windows.back()) {
        m_windows.push_back(widest);
    }
    // The circle's edge, smoothed, once.
    const auto mask = catalog.made().get(std::format("minimap-mask:{}", kCut), [] {
        core::Image circle(kCut, kCut);
        for (u32 y = 0; y < kCut; ++y) {
            for (u32 x = 0; x < kCut; ++x) {
                circle.at(x, y).a = 255;
            }
        }
        ui::maskOval(circle);
        return circle;
    });
    m_mask.reserve(static_cast<std::size_t>(kCut) * kCut);
    for (const auto& pixel : mask.pixels()) {
        m_mask.push_back(pixel.a);
    }
}

int Minimap::window() const noexcept {
    return m_windows.at(m_zoom);
}

void Minimap::zoom(int steps) noexcept {
    const auto last = static_cast<int>(m_windows.size()) - 1;
    // In: fewer pixels of the picture across.
    m_zoom = static_cast<std::size_t>(std::clamp(static_cast<int>(m_zoom) - steps, 0, last));
}

bool Minimap::contains(Vec2 point) const noexcept {
    const Vec2 d = point - m_centre;
    return m_radius > 0.0f && ((d.x * d.x) + (d.y * d.y)) <= m_radius * m_radius;
}

std::optional<Vec2> Minimap::placeAt(Vec2 point, Vec3 party) const noexcept {
    if (!contains(point)) {
        return std::nullopt;
    }
    // The circle shows window() pixels of the picture across, north up.
    const Vec2 pixels = (point - m_centre) / m_radius * (static_cast<float>(window()) / 2.0f);
    return Vec2(party.x + (pixels.x * kUnitsPerPixel), party.y - (pixels.y * kUnitsPerPixel));
}

void Minimap::draw(render::Canvas& canvas, std::string_view mapFile, Vec3 position, float yaw, Vec2 centre,
                   float radius, float scale, float arrowPixel) {
    m_centre = centre;
    m_radius = radius;
    // The picture is named as the map without its extension.
    const auto name = std::string(mapFile.substr(0, mapFile.find('.')));
    if (name != m_map) {
        m_map = name;
        auto image = m_catalog->icon(name);
        m_overview = image ? std::move(image).value() : core::Image();
        m_cutAt.reset();
    }
    if (m_overview.empty()) {
        return;
    }
    // The circle around the party, cut anew when it moves a pixel of the cut.
    const int across = window();
    const float step = static_cast<float>(across) / kCut;
    const auto pixel = overviewPixel(position);
    const IVec3 at(static_cast<int>(std::floor(pixel.x / step)), static_cast<int>(std::floor(pixel.y / step)),
                   across);
    if (m_cutAt != at) {
        core::Image cut(kCut, kCut);
        const int width = static_cast<int>(m_overview.width());
        const int height = static_cast<int>(m_overview.height());
        const float left = pixel.x - (static_cast<float>(across) / 2.0f);
        const float top = pixel.y - (static_cast<float>(across) / 2.0f);
        for (int y = 0; y < kCut; ++y) {
            for (int x = 0; x < kCut; ++x) {
                const int sx = static_cast<int>(std::floor(left + ((static_cast<float>(x) + 0.5f) * step)));
                const int sy = static_cast<int>(std::floor(top + ((static_cast<float>(y) + 0.5f) * step)));
                auto colour = (sx >= 0 && sy >= 0 && sx < width && sy < height)
                                  ? m_overview.at(static_cast<u32>(sx), static_cast<u32>(sy))
                                  : kBeyond;
                colour.a = m_mask[(static_cast<std::size_t>(y) * kCut) + static_cast<std::size_t>(x)];
                cut.at(static_cast<u32>(x), static_cast<u32>(y)) = colour;
            }
        }
        m_view = render::Texture(cut, render::Texture::Filter::Linear);
        m_cutAt = at;
    }
    const Vec2 corner = centre - Vec2(radius);
    const std::array<render::Canvas::Quad, 1> view{{{.position = corner, .size = Vec2(2.0f * radius)}}};
    canvas.draw(m_view, view);

    // The rim, made once for each size.
    const int size = static_cast<int>(std::lround(2.0f * radius));
    if (size != m_rimSize && size > 0) {
        constexpr float kRimWidth = 4.0f;
        const float width = kRimWidth * scale;
        const auto image = m_catalog->made().get(std::format("ring:{}x{}:{}", size, size, width), [&] {
            return ui::ovalRing(static_cast<u32>(size), static_cast<u32>(size), width);
        });
        m_rim = render::Texture(image, render::Texture::Filter::Linear);
        m_rimSize = size;
    }
    canvas.draw(m_rim, view, kRim);

    // The party's arrow in the middle, `arrowPixel` screen pixels a pixel of it.
    if (!m_arrowsLoaded) {
        for (std::size_t i = 0; i < m_arrows.size(); ++i) {
            if (auto image = m_catalog->icon(std::format("MAPDIR{}", i + 1), true)) {
                m_arrows.at(i) = render::Texture(image.value(), render::Texture::Filter::Point);
            }
        }
        m_arrowsLoaded = true;
    }
    const auto& arrow = m_arrows.at(static_cast<std::size_t>(mapArrow(yaw)) - 1);
    if (arrow.valid()) {
        const Vec2 arrowSize = Vec2(arrow.size()) * arrowPixel;
        const Vec2 arrowAt = centre - (arrowSize / 2.0f);
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = {std::round(arrowAt.x), std::round(arrowAt.y)}, .size = arrowSize}}};
        canvas.draw(arrow, quad);
    }
}

} // namespace mm6r::app
