#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/made_series.h"
#include "mm6r/core/image.h"
#include "mm6r/core/types.h"
#include "mm6r/data/font.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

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
    // A hand of the size shown: its pictures at the 60 places, made on another
    // thread (then read from their files) and shown as they come.
    struct Hand {
        std::string key;
        std::unique_ptr<assets::MadeSeries> series;
        std::map<int, render::Texture> textures; // by the place
        int shown = -1;                          // the place last shown
    };
    // The picture of a hand at `place` (of 60); until it is made, where the
    // hand was last (none before its first): no frame waits for it.
    const render::Texture* picture(Hand& hand, char kind, int place, u32 pixels, float length, float width);

    const assets::AssetCatalog* m_catalog;
    std::optional<data::Font> m_script;                             // Book2.FNT
    core::Image m_engraving;                                        // TIME_BG
    std::map<std::string, render::Texture, std::less<>> m_textures; // by what they are and their size
    Hand m_hourHand;
    Hand m_minuteHand;
    render::Texture m_bezel; // ui/images/clock_ring.png
    bool m_bezelLoaded = false;
    Vec2 m_centre{0.0f};
    float m_radius = 0.0f;
};

} // namespace mm6r::app
