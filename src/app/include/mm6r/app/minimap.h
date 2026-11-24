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

namespace mm6r::app {

// Where a point of an outdoor map is on the map's picture (the icon of
// icons.lod named as the map, 512 x 512 for the 128 x 128 cells of 512
// units): 128 units a pixel, north up (x east, y north from the middle).
[[nodiscard]] Vec2 overviewPixel(Vec3 position) noexcept;

// Which of the 8 arrows MAPDIR1 ... MAPDIR8 shows a party facing `yaw`
// (radians, 0 east, counter-clockwise): 1 north-east, 2 north ... 8 east.
[[nodiscard]] int mapArrow(float yaw) noexcept;

// The map of the main screen (06): a circle of an outdoor map's picture
// around the party, north up, the party's arrow in its middle, a raised
// rim round it. Needs `catalog` for its whole life.
class Minimap {
public:
    explicit Minimap(const assets::AssetCatalog& catalog) : m_catalog(&catalog) {}

    // Draws the map `mapFile` (an outdoor map: "oute3.odm") around
    // `position` in a circle of `radius` pixels at `centre`; `scale` is
    // screen pixels to the original's (for the arrow). Nothing for a map
    // without a picture.
    void draw(render::Canvas& canvas, std::string_view mapFile, Vec3 position, float yaw, Vec2 centre,
              float radius, float scale);

private:
    const assets::AssetCatalog* m_catalog;
    std::string m_map;            // whose picture `m_overview` is
    core::Image m_overview;       // its picture
    render::Texture m_view;       // the circle cut from it
    std::optional<IVec2> m_cutAt; // the pixel `m_view` is around
    render::Texture m_rim;
    int m_rimSize = 0;
    std::array<render::Texture, 8> m_arrows; // MAPDIR1 ... MAPDIR8, loaded once
    bool m_arrowsLoaded = false;
};

} // namespace mm6r::app
