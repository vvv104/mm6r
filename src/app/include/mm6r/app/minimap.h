#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/core/image.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::app {

// Where a point of an outdoor map is on the map's picture (the icon of
// icons.lod named as the map, 512 x 512 for the 128 x 128 cells of 512
// units): 128 units a pixel, north up (x east, y north from the middle).
[[nodiscard]] Vec2 overviewPixel(Vec3 position) noexcept;

// Which of the 8 arrows MAPDIR1 ... MAPDIR8 shows a party facing `yaw`
// (radians, 0 east, counter-clockwise): 1 north-east, 2 north ... 8 east.
[[nodiscard]] int mapArrow(float yaw) noexcept;

// How many pixels of a map's picture the minimap shows across at its widest:
// as many as keep the circle on the picture while the party stands at
// `edge` (rules::Travel::edge), the farthest it walks from the middle; the
// whole picture without an edge.
[[nodiscard]] int widestWindow(float edge) noexcept;

// The map of the main screen (06): a circle of an outdoor map's picture
// around the party, north up, the party's arrow in its middle, a raised
// rim round it; zoomed from 64 pixels of the picture across to 128 (as the
// original's widest, where it starts) and to widestWindow(edge), never past
// the picture. Needs `catalog` for its whole life.
class Minimap {
public:
    explicit Minimap(const assets::AssetCatalog& catalog, float edge = 0.0f);

    // Zooms in (positive steps) or out, within the zooms there are.
    void zoom(int steps) noexcept;
    // How many pixels of the picture the circle shows across now.
    [[nodiscard]] int window() const noexcept;
    // Whether `point` (pixels) is in the circle as last drawn.
    [[nodiscard]] bool contains(Vec2 point) const noexcept;
    // The place of the map (x, y in map units) under `point` (pixels) of the
    // circle as last drawn around the party at `party`; nullopt off it.
    [[nodiscard]] std::optional<Vec2> placeAt(Vec2 point, Vec3 party) const noexcept;

    // Draws the map `mapFile` (an outdoor map: "oute3.odm") around
    // `position` in a circle of `radius` pixels at `centre`; `scale` is
    // screen pixels to the original's (for the rim), `arrowPixel` screen
    // pixels a pixel of the party's arrow (arrowPixels: as large as the map). Nothing for a map without a
    // picture.
    void draw(render::Canvas& canvas, std::string_view mapFile, Vec3 position, float yaw, Vec2 centre,
              float radius, float scale, float arrowPixel);

private:
    const assets::AssetCatalog* m_catalog;
    std::string m_map;            // whose picture `m_overview` is
    core::Image m_overview;       // its picture
    render::Texture m_view;       // the circle cut from it
    std::optional<IVec3> m_cutAt; // the pixel of the cut `m_view` is around, and its window
    std::vector<u8> m_mask;       // the circle's alpha, by pixel of the cut
    std::size_t m_zoom = 0;
    std::vector<int> m_windows; // pixels of the picture across, by zoom, nearest first
    Vec2 m_centre{0.0f};
    float m_radius = 0.0f;
    render::Texture m_rim;
    int m_rimSize = 0;
    std::array<render::Texture, 8> m_arrows; // MAPDIR1 ... MAPDIR8, loaded once
    bool m_arrowsLoaded = false;
};

} // namespace mm6r::app
