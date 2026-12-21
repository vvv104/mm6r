#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/camera.h"

#include <array>
#include <memory>
#include <span>

namespace mm6r::render {

// The sky as drawn (05-rendering.md; rules/sky.h, rules/weather.h): where
// the sun and the moon stand, how much of the moon's face is lit and whence
// the sun lights it, and the clouds of the weather: how large their noise is
// (cells a map unit), how far the wind has drifted them (cells, within the
// noise's span) and how long they have been changing their shapes (seconds
// of the game's time as the game runs, within their span). `stars` holds
// where east, north and up lie in the stars' own frame, turning with the
// sky (rules::toStars).
struct SkyLook {
    Vec3 sun{0.0f, 0.0f, 1.0f};
    Vec3 moon{0.0f, 0.0f, -1.0f};
    Vec3 moonLight{0.0f, 0.0f, 1.0f};
    float moonLit = 0.0f;
    float cover = 0.0f;
    float cloudSize = 0.0f;
    float cloudScale = 1.0f / 6000.0f;
    Vec2 cloudDrift{0.0f};
    double cloudSeconds = 0.0;
    float wet = 0.0f; // how wet the ground is after rain, 0..1 (the world's, not the sky's)
    Vec2 wind{0.0f};  // whither the wind blows over the water, as long as it is hard (0..1 or so)
    std::array<Vec3, 3> stars{Vec3(1.0f, 0.0f, 0.0f), Vec3(0.0f, 1.0f, 0.0f), Vec3(0.0f, 0.0f, 1.0f)};
};

// The seconds the waves of the water run by, `seconds` since the map was
// loaded: within an hour, so that floats keep their phases fine.
[[nodiscard]] inline float waterSeconds(double seconds) {
    constexpr double kSpan = 3600.0;
    return static_cast<float>(seconds -
                              (kSpan * static_cast<double>(static_cast<long long>(seconds / kSpan))));
}

// The mean colour of `image` (0..1 each), its transparent pixels left out:
// the water's own colour under our waves. Black for none.
[[nodiscard]] Vec3 meanColour(const core::Image& image);

// How high the clouds' plane stands above the camera, map units.
inline constexpr float kCloudHeight = 12000.0f;

// The clouds' noise repeats every this many cells, and their change of shape
// every this many seconds (fs_sky.sc).
inline constexpr float kCloudSpan = 289.0f;
inline constexpr double kCloudShapeSpan = 144500.0;

// The clouds of `size` (0 small .. 1 large) and `cover`, moved on by `wind`
// (map units a second at the clouds' height) for `seconds`: the drift kept
// within the noise's span, the seconds within theirs.
void driftClouds(SkyLook& sky, float size, float cover, Vec2 wind, double seconds);

// What lies behind the world of an outdoor map: our own sky above the
// horizon (the air by the sun's height, the sun, the moon, the stars and the
// clouds on an endless plane above the camera, SkyLook) and an endless sea at
// height 0 below it, textured with water one texture per terrain cell, so
// that sea and sky meet at the horizon beyond the map's edge
// (05-rendering.md). Drawn as one screen-covering pass in the world view (0)
// without depth, before the world. Needs a live Renderer for its whole life.
class OutdoorBackground {
public:
    // Mip levels of the water texture, level 0 first.
    static core::Result<std::unique_ptr<OutdoorBackground>> create(std::span<const core::Image> water);
    ~OutdoorBackground();

    OutdoorBackground(const OutdoorBackground&) = delete;
    OutdoorBackground& operator=(const OutdoorBackground&) = delete;

    // Between Renderer::beginFrame and the world. `seconds` since the map was
    // opened changes the clouds' shapes and moves the sea by `waterFlow`
    // (textures per second, as IndoorDrawOptions::waterFlow). `brightness`
    // 0..1 darkens the sea and the fogs (the hour; assets/outdoor_lighting.h). `fog`
    // (its colour before the darkening, w 1 to draw it) covers the sea beyond
    // `fogEdge` (the edge and the depth, assets::fogShare) and the sky at the
    // horizon. `mist` and `mistRange`, the map's own fog (as
    // IndoorLighting::mist, its colour before the darkening), fill the sky
    // and cover the sea by its distance.
    void draw(const Camera& camera, IVec2 viewport, double seconds, const SkyLook& sky, Vec2 waterFlow,
              float brightness = 1.0f, Vec4 fog = Vec4(0.0f), Vec2 fogEdge = Vec2(0.0f, 1.0f),
              Vec4 mist = Vec4(0.0f), Vec2 mistRange = Vec2(0.0f, 1.0f)) const;

    // The water's waves as `draw` last worked them out (SeaWaves), for the
    // world's water to take the same: their atlas and the shader's look of
    // them (SeaWaves).
    [[nodiscard]] u16 waveTexture() const;
    [[nodiscard]] Vec4 waveLook() const;
    [[nodiscard]] static Vec4 waveTurns();

private:
    struct State;

    explicit OutdoorBackground(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
