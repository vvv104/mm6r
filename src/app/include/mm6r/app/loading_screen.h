#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace mm6r::app {

// The screen a new game loads behind as the exe shows it (ui/loading.json,
// read from the exe; 06): over `picture` the caster lights her spell
// (`caster` 0 at step 0, 1 at step 1, at `casterAt`), the ball flies from
// `ballFrom` across `ballSpan` less twice its width at steps 2 to steps - 2,
// and the target is struck (`target` 0 at steps - 1, 1 at the last, at
// `targetAt`); a map indoors takes `indoorSteps`, outdoors `outdoorSteps`.
// `leastSeconds`, ours: how long the whole flight takes once the map has
// loaded.
struct LoadingLayout {
    std::string picture;
    std::array<std::string, 2> caster;
    Vec2 casterAt{0.0f};
    std::array<std::string, 2> target;
    Vec2 targetAt{0.0f};
    std::string ball;
    Vec2 ballFrom{0.0f};
    Vec2 ballSpan{0.0f};
    int indoorSteps = 0;
    int outdoorSteps = 0;
    float leastSeconds = 0.0f;
};

[[nodiscard]] core::Result<LoadingLayout> parseLoadingLayout(std::string_view json, std::string_view source);

// What the exe draws over the picture at `step` of `steps`.
struct LoadingShown {
    enum class What : std::uint8_t { Caster, Ball, Target, Nothing };
    What what = What::Nothing;
    std::size_t frame = 0; // of the caster's or the target's two
    Vec2 at{0.0f};         // its top left on the 640 x 480 screen
};
[[nodiscard]] LoadingShown loadingShown(const LoadingLayout& layout, int step, int steps,
                                        float ballWidth) noexcept;

// The step shown: the first while the map loads (`done` below 1), then a
// step each `leastSeconds` / `steps` of the `seconds` since it loaded (ours:
// the loading blocks, so the ball flies once it is over, smoothly).
[[nodiscard]] int loadingStep(float done, double seconds, double leastSeconds, int steps) noexcept;

// The loading screen of a map, drawn in the exe's 640 x 480 scaled to the
// height and centred.
class LoadingScreen {
public:
    LoadingScreen(const assets::AssetCatalog& catalog, LoadingLayout layout, bool indoor);

    // How far the loading has come, 0 to 1.
    void reach(float done) noexcept { m_done = done; }
    // Counts the time once loaded, from the frame after (the frame of the
    // loading itself took its time).
    void update(float seconds) noexcept;
    // Whether the last step has been shown its time once the loading is done.
    [[nodiscard]] bool finished() const noexcept;
    void draw(render::Canvas& canvas, IVec2 viewport) const;

private:
    LoadingLayout m_layout;
    int m_steps = 0;
    render::Texture m_picture;
    std::array<render::Texture, 2> m_caster;
    std::array<render::Texture, 2> m_target;
    render::Texture m_ball;
    float m_done = 0.0f;
    bool m_counting = false;
    double m_seconds = 0.0; // since loaded
};

} // namespace mm6r::app
