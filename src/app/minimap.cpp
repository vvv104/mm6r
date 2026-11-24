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
// The circle shows this many pixels of the picture across (8192 units).
constexpr int kWindow = 64;
constexpr u32 kRim = 0xA0A0A0FF;

} // namespace

Vec2 overviewPixel(Vec3 position) noexcept {
    return {(position.x + kHalfWorld) / kUnitsPerPixel, (kHalfWorld - position.y) / kUnitsPerPixel};
}

int mapArrow(float yaw) noexcept {
    constexpr float kEighth = std::numbers::pi_v<float> / 4.0f;
    const int step = static_cast<int>(std::lround(yaw / kEighth));
    const int direction = ((step % 8) + 8) % 8; // 0 east, 1 north-east ... 7 south-east
    return direction == 0 ? 8 : direction;
}

void Minimap::draw(render::Canvas& canvas, std::string_view mapFile, Vec3 position, float yaw, Vec2 centre,
                   float radius, float scale) {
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
    // The circle around the party, cut anew when it is on another pixel.
    const auto pixel = overviewPixel(position);
    const IVec2 at(static_cast<int>(std::floor(pixel.x)), static_cast<int>(std::floor(pixel.y)));
    if (m_cutAt != at) {
        core::Image cut(kWindow, kWindow);
        const int width = static_cast<int>(m_overview.width());
        const int height = static_cast<int>(m_overview.height());
        for (int y = 0; y < kWindow; ++y) {
            for (int x = 0; x < kWindow; ++x) {
                const int sx = at.x - (kWindow / 2) + x;
                const int sy = at.y - (kWindow / 2) + y;
                // Off the picture: its edge, as the sea goes on.
                const auto cx = static_cast<u32>(std::clamp(sx, 0, width - 1));
                const auto cy = static_cast<u32>(std::clamp(sy, 0, height - 1));
                cut.at(static_cast<u32>(x), static_cast<u32>(y)) = m_overview.at(cx, cy);
                cut.at(static_cast<u32>(x), static_cast<u32>(y)).a = 255;
            }
        }
        ui::maskOval(cut);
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
        m_rim =
            render::Texture(ui::ovalRing(static_cast<u32>(size), static_cast<u32>(size), kRimWidth * scale),
                            render::Texture::Filter::Linear);
        m_rimSize = size;
    }
    canvas.draw(m_rim, view, kRim);

    // The party's arrow in the middle, twice the original's size.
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
        const Vec2 arrowSize = Vec2(arrow.size()) * (2.0f * scale);
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = centre - (arrowSize / 2.0f), .size = arrowSize}}};
        canvas.draw(arrow, quad);
    }
}

} // namespace mm6r::app
