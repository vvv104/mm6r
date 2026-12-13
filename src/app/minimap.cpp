#include "mm6r/app/minimap.h"

#include "mm6r/ui/shapes.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <string_view>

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
// Off the map: dark, until the maps around are shown (the edges of maps joined).
constexpr core::Rgba8 kBeyond{.r = 12, .g = 14, .b = 22, .a = 255};

// The indoor map's background.
// The indoor map's background, the original's MAPBACK: a blue shape on its
// sky, flat inside, darker towards its edge (indoorBackground).
constexpr std::string_view kIndoorBack = "MAPBACK";
// The exe's indoor scales: 2^8 to 2^12 sixty-fourth-thousandths of a pixel a
// unit, over the 128 pixels across of the original's widest view.
constexpr float kOriginalAcross = 128.0f;
constexpr float kFixed = 65536.0f;
constexpr int kNearestScale = 12;

} // namespace

void drawImageLine(core::Image& image, Vec2 a, Vec2 b, int width, core::Rgba8 colour) {
    const float length = std::max(std::abs(b.x - a.x), std::abs(b.y - a.y));
    const int steps = std::max(1, static_cast<int>(std::ceil(length)));
    const auto w = static_cast<int>(image.width());
    const auto h = static_cast<int>(image.height());
    // Off the image altogether: nothing.
    if ((a.x < 0.0f && b.x < 0.0f) || (a.y < 0.0f && b.y < 0.0f) ||
        (a.x >= static_cast<float>(w) && b.x >= static_cast<float>(w)) ||
        (a.y >= static_cast<float>(h) && b.y >= static_cast<float>(h))) {
        return;
    }
    const int low = -(width - 1) / 2;
    for (int i = 0; i <= steps; ++i) {
        const Vec2 p = a + ((b - a) * (static_cast<float>(i) / static_cast<float>(steps)));
        const int x0 = static_cast<int>(std::floor(p.x)) + low;
        const int y0 = static_cast<int>(std::floor(p.y)) + low;
        for (int y = y0; y < y0 + width; ++y) {
            for (int x = x0; x < x0 + width; ++x) {
                if (x >= 0 && y >= 0 && x < w && y < h) {
                    image.at(static_cast<u32>(x), static_cast<u32>(y)) = colour;
                }
            }
        }
    }
}

core::Image indoorBackground(const core::Image& mapBack, u32 side, float pixelsPerOriginal) {
    core::Image back(side, side);
    if (mapBack.width() <= kMapBackRimFrom + kMapBackRim || mapBack.height() <= kMapBackRimRow) {
        return back;
    }
    const float half = static_cast<float>(side) / 2.0f;
    for (u32 y = 0; y < side; ++y) {
        for (u32 x = 0; x < side; ++x) {
            const float dx = static_cast<float>(x) + 0.5f - half;
            const float dy = static_cast<float>(y) + 0.5f - half;
            const float in = std::max(0.0f, half - std::sqrt((dx * dx) + (dy * dy))) / pixelsPerOriginal;
            const u32 step = std::min(kMapBackRim, static_cast<u32>(in));
            back.at(x, y) = mapBack.at(kMapBackRimFrom + step, kMapBackRimRow);
        }
    }
    return back;
}

u8 outlineGrey(float height) noexcept {
    // The exe's table: 101 greys of 5 bits a channel, from 12 at 800 units
    // off to 25 at the party's height, a step every 8 of its entries.
    constexpr int kSteps = 100;
    const int off = std::min(kSteps, static_cast<int>(std::abs(height)) / 8);
    const int level = 12 + ((kSteps - off + 4) / 8);
    return static_cast<u8>(level * 255 / 31);
}

float indoorUnitsAcross(int zoom) noexcept {
    const int scale = kNearestScale - std::clamp(zoom, 0, kIndoorZooms - 1);
    return kOriginalAcross * kFixed / static_cast<float>(1 << scale);
}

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
    if (m_indoor) {
        m_indoorZoom = std::clamp(m_indoorZoom - steps, 0, kIndoorZooms - 1);
        return;
    }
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

std::optional<Vec2> markPixel(Vec2 at, Vec3 party, float unitsAcross, Vec2 centre, float radius) noexcept {
    const Vec2 offset = Vec2(at.x - party.x, party.y - at.y) * (2.0f * radius / unitsAcross);
    if (unitsAcross <= 0.0f || glm::length(offset) > radius) {
        return std::nullopt;
    }
    return centre + offset;
}

bool eventOutline(const data::BlvMap& map, const data::BlvOutline& outline) noexcept {
    const auto clickable = [&](std::uint16_t face) {
        return face < map.faces.size() && (map.faces[face].attributes & data::BlvFace::kClickable) != 0;
    };
    const auto event = [&](std::uint16_t face) {
        if (face >= map.faces.size()) {
            return false;
        }
        const auto extra = map.faces[face].extra;
        return extra < map.faceExtras.size() && map.faceExtras[extra].event != 0;
    };
    return (clickable(outline.face1) || clickable(outline.face2)) &&
           (event(outline.face1) || event(outline.face2));
}

void Minimap::draw(render::Canvas& canvas, std::string_view mapFile, Vec3 position, float yaw, Vec2 centre,
                   float radius, float arrowPixel, std::span<const game::World::MapMark> marks) {
    m_centre = centre;
    m_radius = radius;
    m_indoor = false;
    m_indoorCutAt.reset();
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
    present(canvas, yaw, centre, radius, arrowPixel, marks, position,
            static_cast<float>(across) * kUnitsPerPixel);
}

void Minimap::drawIndoor(render::Canvas& canvas, const data::BlvMap& map, std::span<const Vec3> vertices,
                         const std::vector<bool>* seen, Vec3 position, float yaw, Vec2 centre, float radius,
                         float arrowPixel, std::span<const game::World::MapMark> marks, bool events) {
    m_centre = centre;
    m_radius = radius;
    if (!m_indoor) {
        m_indoor = true;
        m_cutAt.reset();
        m_map.clear();
        m_indoorCutAt.reset();
    }
    if (!m_backLoaded) {
        if (auto image = m_catalog->icon(kIndoorBack)) {
            m_back = indoorBackground(image.value(), kCut, static_cast<float>(kCut) / kOriginalAcross);
        }
        m_backLoaded = true;
    }
    const float across = indoorUnitsAcross(m_indoorZoom);
    const float unitsPerPixel = across / kCut;
    int seenCount = 0;
    if (seen != nullptr) {
        for (const bool outline : *seen) {
            seenCount += outline ? 1 : 0;
        }
    }
    const std::array<int, 6> at{static_cast<int>(std::floor(position.x / unitsPerPixel)),
                                static_cast<int>(std::floor(position.y / unitsPerPixel)),
                                m_indoorZoom,
                                static_cast<int>(std::floor(position.z / 8.0f)),
                                seenCount,
                                events ? 1 : 0};
    if (m_indoorCutAt != at || m_indoorMap != &map) {
        core::Image cut = m_back.empty() ? core::Image(kCut, kCut) : m_back;
        const auto point = [&](std::uint16_t vertex) {
            if (vertex < vertices.size()) {
                return vertices[vertex];
            }
            const auto& v = map.vertices.at(vertex);
            return Vec3(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
        };
        // A line a pixel of the original's wide.
        const int width = std::max(1, static_cast<int>(std::lround(kCut / kOriginalAcross)));
        const Vec2 middle(static_cast<float>(kCut) / 2.0f);
        const auto onCut = [&](Vec3 p) {
            return middle + (Vec2(p.x - position.x, position.y - p.y) / unitsPerPixel);
        };
        for (std::size_t i = 0; seen != nullptr && i < map.outlines.size() && i < seen->size(); ++i) {
            const auto& outline = map.outlines[i];
            if (!(*seen)[i] || outline.vertex1 >= map.vertices.size() ||
                outline.vertex2 >= map.vertices.size()) {
                continue;
            }
            const Vec3 a = point(outline.vertex1);
            const Vec3 b = point(outline.vertex2);
            const u8 grey = outlineGrey(((a.z + b.z) / 2.0f) - position.z);
            drawImageLine(cut, onCut(a), onCut(b), width, {.r = grey, .g = grey, .b = grey, .a = 255});
        }
        // Over them those of the faces clicked for an event (the exe's cyan).
        for (std::size_t i = 0; events && seen != nullptr && i < map.outlines.size() && i < seen->size();
             ++i) {
            const auto& outline = map.outlines[i];
            if (!(*seen)[i] || outline.vertex1 >= map.vertices.size() ||
                outline.vertex2 >= map.vertices.size() || !eventOutline(map, outline)) {
                continue;
            }
            drawImageLine(cut, onCut(point(outline.vertex1)), onCut(point(outline.vertex2)), width,
                          {.r = 0, .g = 255, .b = 255, .a = 255});
        }
        for (u32 y = 0; y < kCut; ++y) {
            for (u32 x = 0; x < kCut; ++x) {
                cut.at(x, y).a = m_mask[(static_cast<std::size_t>(y) * kCut) + x];
            }
        }
        m_view = render::Texture(cut, render::Texture::Filter::Linear);
        m_indoorCutAt = at;
        m_indoorMap = &map;
    }
    present(canvas, yaw, centre, radius, arrowPixel, marks, position, across);
}

void Minimap::present(render::Canvas& canvas, float yaw, Vec2 centre, float radius, float arrowPixel,
                      std::span<const game::World::MapMark> marks, Vec3 position, float unitsAcross) {
    const Vec2 corner = centre - Vec2(radius);
    const std::array<render::Canvas::Quad, 1> view{{{.position = corner, .size = Vec2(2.0f * radius)}}};
    canvas.draw(m_view, view);

    // Wizard Eye's dots in the exe's colours (FUN_00437220), two of the
    // original's pixels across, a missile's one.
    using Kind = game::World::MapMark::Kind;
    const float pixel = 2.0f * radius / kOriginalAcross;
    for (const auto& mark : marks) {
        const auto at = markPixel(mark.at, position, unitsAcross, centre, radius);
        if (!at) {
            continue;
        }
        u32 colour = 0xFF0000FFU;
        if (mark.kind == Kind::Monster) {
            colour = 0x00FF00FFU;
        } else if (mark.kind == Kind::Dead) {
            colour = 0xFFFF00FFU;
        } else if (mark.kind == Kind::Item) {
            colour = 0x0000FFFFU;
        }
        const float side = mark.kind == Kind::Missile ? pixel : 2.0f * pixel;
        canvas.fill(*at - Vec2(side / 2.0f), Vec2(side), colour);
    }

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
    // The glass over it all.
    canvas.dome(view[0]);
}

} // namespace mm6r::app
