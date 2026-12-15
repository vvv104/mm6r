#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/core/image.h"
#include "mm6r/core/types.h"
#include "mm6r/data/font.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"
#include "mm6r/ui/clock_face.h"

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace mm6r::app {

// The clock of the main screen (06, the user's design): at the top left as
// the map is at the top right, as large, a raised rim round an old clock on
// parchment (ui/clock_face.h) with cast silver hands, the moon's phase under
// twelve, the day at nine, the month at three and the year at six in the
// original's script. Its pictures are made once for each size (the hands
// for each of their 60 places) and kept. Needs `catalog` for its whole life.
class ClockDial {
public:
    // `strokes`: the engraving of its face (ui/models/clock_strokes.json).
    ClockDial(const assets::AssetCatalog& catalog, std::vector<ui::ClockStroke> strokes);

    // What it shows.
    struct Reading {
        int hour = 0;      // 0..23
        int minute = 0;    // 0..59
        int day = 1;       // of the month, from 1
        std::string month; // its name, shortened to its first three letters here
        int year = 0;
        std::string moon{}; // the picture of the moon's phase (icons.lod); none: no moon
    };

    // Draws it in a circle of `radius` pixels at `centre` under a watch glass
    // (render::Canvas::dome).
    void draw(render::Canvas& canvas, const Reading& reading, Vec2 centre, float radius);
    // Whether `point` (pixels) is in the circle as last drawn.
    [[nodiscard]] bool contains(Vec2 point) const noexcept;

private:
    const render::Texture* made(const std::string& key, const auto& make);
    // `text` in the script, `height` pixels tall; `night`: in steel grey ink.
    const render::Texture* text(const std::string& text, float height, bool night);

    const assets::AssetCatalog* m_catalog;
    std::vector<ui::ClockStroke> m_strokes;
    core::Image m_hourHand;             // its silhouette (ui/images/clock_hand_hour.png)
    core::Image m_minuteHand;           // its silhouette (ui/images/clock_hand_minute.png)
    std::optional<data::Font> m_script; // Book2.FNT
    core::Image m_engraving;            // TIME_BG
    std::map<std::string, render::Texture, std::less<>> m_textures; // by what they are and their size
    Vec2 m_centre{0.0f};
    float m_radius = 0.0f;
};

} // namespace mm6r::app
