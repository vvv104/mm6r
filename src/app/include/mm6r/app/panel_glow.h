#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/core/image.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace mm6r::app {

// The sparkles of frame `index` of `frames` (all of one size): its pixels
// well lighter than the steady picture there, the rest left transparent.
// The panel's glimmers of the exe are whole pictures of the apple or the
// coins and the stone round them, the sparkles adding light to them.
[[nodiscard]] core::Image sparklesOf(std::span<const core::Image> frames, std::size_t index);

// The steady picture of `frames`: the darkest each of them shows at a pixel.
[[nodiscard]] core::Image steadyOf(std::span<const core::Image> frames);

// The middle of the box round the pixels of `image` that `is` holds;
// nullopt when none does.
[[nodiscard]] std::optional<Vec2> middleOf(const core::Image& image,
                                           const std::function<bool(core::Rgba8)>& is);

// Whether a colour is the apple's red, and the coins' gold.
[[nodiscard]] bool appleRed(core::Rgba8 colour) noexcept;
[[nodiscard]] bool coinGold(core::Rgba8 colour) noexcept;

// The glimmer over the food and the gold as they change (06, read from the
// exe): the groups glow03 and glow05 of dift.bin, once through as either
// changes, their sparkles over our apple and coins, the middle of the
// exe's apple or coins on the middle of ours. Needs `catalog` for its whole
// life.
class PanelGlow {
public:
    enum class Which : std::uint8_t { Food, Gold };

    // Null without the groups.
    static std::unique_ptr<PanelGlow> open(const assets::AssetCatalog& catalog);

    // Begins `which` from its first frame.
    void restart(Which which) noexcept;
    // Moves the glimmers on by `seconds`; one through stops.
    void step(float seconds) noexcept;
    // The sparkles of `which` while it glimmers, the middle of the exe's
    // apple or coins at `middle` (screen pixels), `scale` screen pixels to
    // the original's.
    void draw(render::Canvas& canvas, Which which, Vec2 middle, float scale) const;

private:
    struct Glow {
        std::vector<render::Texture> frames; // the sparkles
        std::vector<int> times;              // of each frame, ticks (1/128 s)
        Vec2 middle{0.0f};                   // of the apple or the coins in a frame
        int length = 0;                      // ticks
        int ticks = -1;                      // into it; below 0 not glimmering
    };
    PanelGlow() = default;
    std::array<Glow, 2> m_glows;
};

} // namespace mm6r::app
