#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::app {

// The screen a new game loads behind as the exe shows it (ui/loading.json,
// read from the exe; 06): over `picture` the caster lights her spell
// (`caster` 0 at step 0, 1 at step 1, at `casterAt`), the ball flies from
// `ballFrom` across `ballSpan` less twice its width at steps 2 to steps - 2,
// and the target is struck (`target` 0 at steps - 1, 1 at the last, at
// `targetAt`); a map indoors takes `indoorSteps`, outdoors `outdoorSteps`.
// `leastSeconds`, ours: the whole flight takes no less, however fast the
// map loads.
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
    // The bar shown as the party goes from map to map (FUN_00438e20): the
    // picture at barAt, the sand glass's sprite group with its middle at
    // glassAt, the fill from fillAt as wide as the steps' share
    // of fillSize.x; all on the exe's 640 x 480, its view's middle at
    // viewMiddle (put at the middle of ours).
    std::string bar;
    Vec2 barAt{0.0f};
    std::string glass;
    Vec2 glassAt{0.0f};
    Vec2 fillAt{0.0f};
    Vec2 fillSize{0.0f};
    std::uint32_t fillColour = 0;
    Vec2 viewMiddle{0.0f};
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

// The step shown: as far as the share of the loading `done` (the last but one
// till it is all done, the last then; as the exe, whose ball moves as its
// loading goes on), but no more than a step each `leastSeconds` / `steps` of
// the `seconds` the screen has been shown (ours: no flash on a fast machine).
[[nodiscard]] int loadingStep(float done, double seconds, double leastSeconds, int steps) noexcept;

// The width of the bar's fill at `step` of `steps`: the step's share of
// `span`, cut to whole pixels (the exe's).
[[nodiscard]] float barFill(int step, int steps, float span) noexcept;

// The loading screen of a map, drawn in the exe's 640 x 480 scaled to the
// height and centred.
class LoadingScreen {
public:
    LoadingScreen(const assets::AssetCatalog& catalog, LoadingLayout layout, bool indoor);

    // How far the loading has come, 0 to 1.
    void reach(float done) noexcept { m_done = done; }
    // Counts the time it has been shown.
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
    double m_seconds = 0.0;     // shown
    double m_lastSeconds = 0.0; // the last step shown
};

// The bar over the last frame of the map left as the next loads, drawn in the
// exe's 640 x 480 scaled to the height, its view's middle at ours; its steps
// as the loading screen's.
class MapChangeBar {
public:
    MapChangeBar(const assets::AssetCatalog& catalog, LoadingLayout layout, bool indoor);

    // How far the loading has come, 0 to 1.
    void reach(float done) noexcept { m_done = done; }
    void update(float seconds) noexcept;
    // Whether the bar is full and has been shown so a step's time.
    [[nodiscard]] bool finished() const noexcept;
    void draw(render::Canvas& canvas, IVec2 viewport) const;

private:
    const assets::AssetCatalog* m_catalog = nullptr;
    LoadingLayout m_layout;
    int m_steps = 0;
    render::Texture m_bar;
    std::vector<std::pair<std::string, render::Texture>> m_glass; // its pictures by name
    std::optional<std::size_t> m_glassGroup;
    float m_done = 0.0f;
    double m_seconds = 0.0;
    double m_lastSeconds = 0.0;
};

} // namespace mm6r::app
