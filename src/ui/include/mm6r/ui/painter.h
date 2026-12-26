#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"
#include "mm6r/ui/caps_font.h"
#include "mm6r/ui/gem_model.h"
#include "mm6r/ui/layout.h"
#include "mm6r/ui/shapes.h"
#include "mm6r/ui/strings.h"

#include <array>
#include <functional>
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
    // A picture of the caller's, drawn where a node names it (`image` or
    // what `imageFrom` gives); `make` is called only while it is not kept.
    void provide(const std::string& name, const std::function<core::Image()>& make);
    // The picture provided as `name` let go.
    void forget(const std::string& name);
    // The model of the cut stones whose `model` is `name`.
    void provideModel(const std::string& name, GemModel model);
    // The small capitals of the labels that ask for them (`caps`), kept by
    // the caller; null: those in the font.
    void setCaps(const CapsFont* caps) noexcept { m_caps = caps; }

private:
    // The picture `name`, cut to `crop` (x, y, width, height in its pixels) when
    // given, then to an oval when `oval`, its outline of `clearEdge` taken off,
    // then turned `rotate` degrees clockwise, made `smooth` times larger with its
    // edge smoothed (core::smoothedEdges) when above 1.
    const render::Texture* icon(const std::string& name, bool colorKey, bool oval = false, int darkBelow = 0,
                                const std::optional<std::array<float, 4>>& crop = std::nullopt,
                                float rotate = 0.0f, std::optional<std::uint32_t> clearEdge = std::nullopt,
                                bool clearBlack = false, int smooth = 0);
    // The surface map of the tube of an arc node of `size` pixels, made once for each size.
    const render::Texture& arc(const Node& node, Vec2 size, float scale);
    // A round button of `node` (`rim` set) `size` across.
    const render::Texture* round(const Node& node, const std::string& face, Vec2 size);
    // The button of `node`'s icon with its engraving pressed in.
    const render::Texture* pressed(const Node& node);
    // The icon of `node` with its own mark wiped (Node::wipe), made once.
    const render::Texture* wiped(const Node& node);
    void drawArc(render::Canvas& canvas, const Placed& placed, float scale, const Bindings& bindings);
    void drawGrid(render::Canvas& canvas, const Placed& grid, float scale, const Bindings& bindings);
    // A `caps` label's text in the small capitals, as it is aligned, its middle on the
    // label's, tinted by its colour.
    void drawCaps(render::Canvas& canvas, const Placed& label, std::string_view text, float scale,
                  std::uint32_t colour);

    const assets::AssetCatalog* m_catalog;
    const assets::FontAtlas* m_font;
    const render::Texture* m_fontTexture;
    const CapsFont* m_caps = nullptr;
    std::map<std::string, render::Texture, std::less<>> m_icons; // an empty texture for an icon not found
    std::map<std::string, GemModel, std::less<>> m_models;
};

} // namespace mm6r::ui
