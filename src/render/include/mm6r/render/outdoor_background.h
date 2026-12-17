#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/camera.h"

#include <memory>
#include <span>

namespace mm6r::render {

// The sky as drawn (05-rendering.md; rules/sky.h, rules/weather.h): where
// the sun and the moon stand, how much of the moon's face is lit and whence
// the sun lights it, and the clouds of the weather, drifted so far by the
// wind (map units).
struct SkyLook {
    Vec3 sun{0.0f, 0.0f, 1.0f};
    Vec3 moon{0.0f, 0.0f, -1.0f};
    Vec3 moonLight{0.0f, 0.0f, 1.0f};
    float moonLit = 0.0f;
    float cover = 0.0f;
    float cloudSize = 0.0f;
    Vec2 cloudDrift{0.0f};
};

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

private:
    struct State;

    explicit OutdoorBackground(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
