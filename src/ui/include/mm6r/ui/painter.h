#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"
#include "mm6r/ui/layout.h"
#include "mm6r/ui/shapes.h"
#include "mm6r/ui/strings.h"

#include <array>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace mm6r::ui {

// Draws placed layouts (06-ui-overlay.md): images and buttons from the icons
// of icons.lod, labels in the player's bitmap font at a whole multiple of
// its pixels. Keeps the textures of the icons it drew.
class Painter {
public:
    Painter(const assets::AssetCatalog& catalog, const assets::FontAtlas& font,
            const render::Texture& fontTexture)
        : m_catalog(&catalog), m_font(&font), m_fontTexture(&fontTexture) {}

    // Draws `placed` (from arrange at `scale` pixels to a unit) in its order.
    void draw(render::Canvas& canvas, const std::vector<Placed>& placed, float scale, const Strings& strings,
              const Bindings& bindings);

private:
    // The picture `name`, cut to `crop` (x, y, width, height in its pixels) when
    // given and then to an oval when `oval`.
    const render::Texture* icon(const std::string& name, bool colorKey, bool oval = false, int darkBelow = 0,
                                const std::optional<std::array<float, 4>>& crop = std::nullopt);
    // A layer of the tube of an arc node of `size` pixels, made once for each size.
    const render::Texture& arc(const Node& node, Vec2 size, float scale, TubeLayer layer);
    // A round button of `node` (`rim` set) `size` across.
    const render::Texture* round(const Node& node, const std::string& face, Vec2 size);
    // A pavilion (ui::pavilion) of the textures "door wall roof", made once
    // for its size in pixels.
    const render::Texture* pavilionOf(const std::string& textures, Vec2 size);
    void drawArc(render::Canvas& canvas, const Placed& placed, float scale, const Bindings& bindings);
    void drawGrid(render::Canvas& canvas, const Placed& grid, float scale, const Bindings& bindings);

    const assets::AssetCatalog* m_catalog;
    const assets::FontAtlas* m_font;
    const render::Texture* m_fontTexture;
    std::map<std::string, render::Texture, std::less<>> m_icons; // an empty texture for an icon not found
};

} // namespace mm6r::ui
