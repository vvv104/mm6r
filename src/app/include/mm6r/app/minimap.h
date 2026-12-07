#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/core/image.h"
#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/game/world.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <array>
#include <optional>
#include <span>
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

// Draws a line from `a` to `b` (pixels of `image`) `width` pixels wide in
// `colour`, what of it is on the image (the indoor maps' outlines).
void drawImageLine(core::Image& image, Vec2 a, Vec2 b, int width, core::Rgba8 colour);

// The background of the indoor minimap, `side` pixels square, made of the
// original's MAPBACK (`mapBack`) without its sky and buttons: its blue
// shape is flat inside and darker towards its edge, as row kMapBackRimRow
// shows from pixel kMapBackRimFrom (the edge) for kMapBackRim pixels in; the
// circle takes that darkening at its edge, `pixelsPerOriginal` of its
// pixels a pixel of the original's, flat beyond.
inline constexpr u32 kMapBackRimRow = 80;
inline constexpr u32 kMapBackRimFrom = 1;
inline constexpr u32 kMapBackRim = 21;
[[nodiscard]] core::Image indoorBackground(const core::Image& mapBack, u32 side, float pixelsPerOriginal);

// The grey (0 to 255) of an outline on the indoor maps whose middle is
// `height` above or below the party, as the exe's (FUN_00437220): lighter
// the nearer, a step every 8 units, no darker from 800 on.
[[nodiscard]] u8 outlineGrey(float height) noexcept;

// How many units of an indoor map the minimap shows across at `zoom` (0 the
// nearest): the exe's scales, 1/16 to 1/256 of a pixel a unit over the 128
// pixels across of its widest outdoor view, twice as far each.
inline constexpr int kIndoorZooms = 5;
inline constexpr int kFirstIndoorZoom = 2; // the exe's 1/64
[[nodiscard]] float indoorUnitsAcross(int zoom) noexcept;

// Where the point `at` (x, y of the map) falls on a circle of `radius`
// pixels at `centre` that shows `unitsAcross` of the map around `party`,
// north up; nullopt outside the circle.
[[nodiscard]] std::optional<Vec2> markPixel(Vec2 at, Vec3 party, float unitsAcross, Vec2 centre,
                                            float radius) noexcept;

// Whether an outline of an indoor map is of a face clicked for an event,
// shown by Wizard Eye at Master (read from the exe, FUN_00437220: one of its
// two faces clickable, one with an event).
[[nodiscard]] bool eventOutline(const data::BlvMap& map, const data::BlvOutline& outline) noexcept;

// The map of the main screen (06): a circle of an outdoor map's picture
// around the party, north up, the party's arrow in its middle, a raised
// rim round it; zoomed from 64 pixels of the picture across to 128 (as the
// original's widest, where it starts) and to widestWindow(edge), never past
// the picture. Needs `catalog` for its whole life.
class Minimap {
public:
    explicit Minimap(const assets::AssetCatalog& catalog, float edge = 0.0f);

    // Zooms in (positive steps) or out, within the zooms there are, of the
    // map last drawn (outdoor or indoor).
    void zoom(int steps) noexcept;
    // How many pixels of the picture the circle shows across now.
    [[nodiscard]] int window() const noexcept;
    // Whether `point` (pixels) is in the circle as last drawn.
    [[nodiscard]] bool contains(Vec2 point) const noexcept;
    // The place of the map (x, y in map units) under `point` (pixels) of the
    // circle as last drawn around the party at `party`; nullopt off it.
    [[nodiscard]] std::optional<Vec2> placeAt(Vec2 point, Vec3 party) const noexcept;

    // Draws the map `mapFile` (an outdoor map: "oute3.odm") around
    // `position` in a circle of `radius` pixels at `centre` under a watch
    // glass (render::Canvas::dome); `arrowPixel` screen
    // pixels a pixel of the party's arrow (arrowPixels: as large as the map). Nothing for a map without a
    // picture.
    // `marks`: Wizard Eye's (game::World::mapMarks), each a dot of the exe's
    // colour over the map.
    void draw(render::Canvas& canvas, std::string_view mapFile, Vec3 position, float yaw, Vec2 centre,
              float radius, float arrowPixel, std::span<const game::World::MapMark> marks = {});
    // The same indoors (read from the exe, FUN_00437220): over
    // indoorBackground the
    // outlines of `map` the party has seen (`seen`, by outline; none: none),
    // their ends where `vertices` has them (doors moved; the stored ones
    // past its end), each outlineGrey of how far its middle is from the
    // party's feet; north up, indoorUnitsAcross of the zoom across.
    // With `events`, the outlines seen of faces clicked for an event in the
    // exe's cyan (Wizard Eye at Master).
    void drawIndoor(render::Canvas& canvas, const data::BlvMap& map, std::span<const Vec3> vertices,
                    const std::vector<bool>* seen, Vec3 position, float yaw, Vec2 centre, float radius,
                    float arrowPixel, std::span<const game::World::MapMark> marks = {}, bool events = false);

private:
    // The cut `m_view` in the circle, the party's arrow, the glass over them.
    void present(render::Canvas& canvas, float yaw, Vec2 centre, float radius, float arrowPixel,
                 std::span<const game::World::MapMark> marks, Vec3 position, float unitsAcross);

    const assets::AssetCatalog* m_catalog;
    std::string m_map;            // whose picture `m_overview` is
    core::Image m_overview;       // its picture
    render::Texture m_view;       // the circle cut from it
    std::optional<IVec3> m_cutAt; // the pixel of the cut `m_view` is around, and its window
    std::vector<u8> m_mask;       // the circle's alpha, by pixel of the cut
    std::size_t m_zoom = 0;
    int m_indoorZoom = kFirstIndoorZoom;
    bool m_indoor = false; // the map last drawn is indoor
    core::Image m_back;    // MAPBACK, cut to the circle
    bool m_backLoaded = false;
    // What the indoor cut was made for: the party's cut pixel, the zoom,
    // its height by 8, the outlines seen, the events shown, the map.
    std::optional<std::array<int, 6>> m_indoorCutAt;
    const data::BlvMap* m_indoorMap = nullptr;
    std::vector<int> m_windows; // pixels of the picture across, by zoom, nearest first
    Vec2 m_centre{0.0f};
    float m_radius = 0.0f;
    std::array<render::Texture, 8> m_arrows; // MAPDIR1 ... MAPDIR8, loaded once
    bool m_arrowsLoaded = false;
};

} // namespace mm6r::app
