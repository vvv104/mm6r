#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/assets/smacker_video.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::app {

// Where an image of `image` pixels goes to cover a frame of `frame` pixels,
// keeping its proportions: centred, cut at the sides that stick out.
struct Cover {
    Vec2 position{0.0f};
    Vec2 size{0.0f};
};
[[nodiscard]] Cover coverRect(IVec2 image, IVec2 frame);

// What the house screen shows (06-ui-overlay.md): texts from the data.
struct HouseContent {
    std::string name;                 // the house's
    std::string owner;                // "Aaron the Stablemaster"
    std::string notice;               // a line above the choices (no journey today), or empty
    std::vector<std::string> choices; // journeys and topics
    std::size_t selected = 0;
    std::string message; // what was last said, or empty
    std::string exit;    // "Exit Building"
};

// The screen of a house the party is in: its interior (the house's video)
// over the whole frame instead of the view of the world, and the panel of
// the house on the right as in the original, drawn semi-transparent over it.
class HouseScreen {
public:
    // `video`: the name of the house's video (rules::HouseVideos), none
    // without one; `portrait`: an icon of icons.lod (NPC<n>), none without
    // one. A video or portrait that cannot be read is left out.
    static std::unique_ptr<HouseScreen> open(const assets::AssetCatalog& catalog, std::string_view video,
                                             std::string_view portrait);

    // Plays the video on by `seconds`.
    core::Result<void> update(float seconds);

    // Draws the screen over a frame of `viewport` pixels with `font`
    // (`fontTexture` its image).
    void draw(render::Canvas& canvas, IVec2 viewport, const assets::FontAtlas& font,
              const render::Texture& fontTexture, const HouseContent& content) const;

private:
    HouseScreen() = default;

    std::optional<assets::SmackerVideo> m_video;
    render::Texture m_frame;  // the video's current frame
    double m_frameTime = 0.0; // since the frame was shown
    render::Texture m_portrait;
};

} // namespace mm6r::app
