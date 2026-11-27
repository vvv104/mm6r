#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/core/image.h"
#include "mm6r/core/types.h"
#include "mm6r/data/font.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <future>
#include <map>
#include <optional>
#include <string>

namespace mm6r::app {

// The clock of the main screen (06, the user's design): at the top left as
// the map is at the top right, as large, a raised rim round an old clock on
// parchment (ui/clock_face.h) with cast silver hands, the moon's phase under
// twelve, the day at nine, the month at three and the year at six in the
// original's script. Its pictures are made once for each size (the hands
// for each of their 60 places) and kept. Needs `catalog` for its whole life.
class ClockDial {
public:
    explicit ClockDial(const assets::AssetCatalog& catalog);

    // What it shows.
    struct Reading {
        int hour = 0;      // 0..23
        int minute = 0;    // 0..59
        int day = 1;       // of the month, from 1
        std::string month; // its name, shortened to its first three letters here
        int year = 0;
        std::string moon; // the picture of the moon's phase (icons.lod); none: no moon
    };

    // Draws it in a circle of `radius` pixels at `centre`; `scale` is screen
    // pixels to the original's (for the rim).
    void draw(render::Canvas& canvas, const Reading& reading, Vec2 centre, float radius, float scale);
    // Whether `point` (pixels) is in the circle as last drawn.
    [[nodiscard]] bool contains(Vec2 point) const noexcept;

private:
    const render::Texture* made(const std::string& key, const auto& make);
    const render::Texture* text(const std::string& text, float height);
    // The picture of a hand at `place` (of 60), and the next place's made
    // meanwhile on another thread, so that a hand moving on is ready (a hand
    // is made once, then read from its file).
    const render::Texture* hand(char kind, int place, u32 pixels, float length, float width);

    const assets::AssetCatalog* m_catalog;
    std::optional<data::Font> m_script;                                     // Book2.FNT
    core::Image m_engraving;                                                // TIME_BG
    std::map<std::string, render::Texture, std::less<>> m_textures;         // by what they are and their size
    std::map<std::string, std::future<core::Image>, std::less<>> m_pending; // hands being made
    render::Texture m_bezel; // ui/images/clock_ring.png
    bool m_bezelLoaded = false;
    Vec2 m_centre{0.0f};
    float m_radius = 0.0f;
};

} // namespace mm6r::app
