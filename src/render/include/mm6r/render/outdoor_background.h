#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/camera.h"

#include <memory>
#include <span>

namespace mm6r::render {

// What lies behind the world of an outdoor map: an endless cloud plane above
// the camera, textured with the map's sky and drifting with time, and an
// endless sea at height 0 below it, textured with water one texture per
// terrain cell, so that sea and sky meet at the horizon beyond the map's
// edge (05-rendering.md). Drawn as one screen-covering pass in the world view
// (0) without depth, before the world. Needs a live Renderer for its whole
// life.
class OutdoorBackground {
public:
    // Mip levels of the sky and water textures, level 0 first.
    static core::Result<std::unique_ptr<OutdoorBackground>> create(std::span<const core::Image> sky,
                                                                   std::span<const core::Image> water);
    ~OutdoorBackground();

    OutdoorBackground(const OutdoorBackground&) = delete;
    OutdoorBackground& operator=(const OutdoorBackground&) = delete;

    // Between Renderer::beginFrame and the world. `seconds` since the map was
    // opened moves the clouds by `cloudFlow` and the sea by `waterFlow`
    // (textures per second, as IndoorDrawOptions::waterFlow). `brightness`
    // 0..1 darkens sky and sea (the hour; assets/outdoor_lighting.h). `fog`
    // (its colour before the darkening, w 1 to draw it) covers the sea beyond
    // `fogEdge` (the edge and the depth, assets::fogShare) and the sky at the
    // horizon. `mist` and `mistRange`, the map's own fog (as
    // IndoorLighting::mist, its colour before the darkening), fill the sky
    // and cover the sea by its distance.
    void draw(const Camera& camera, IVec2 viewport, double seconds, Vec2 cloudFlow, Vec2 waterFlow,
              float brightness = 1.0f, Vec4 fog = Vec4(0.0f), Vec2 fogEdge = Vec2(0.0f, 1.0f),
              Vec4 mist = Vec4(0.0f), Vec2 mistRange = Vec2(0.0f, 1.0f)) const;

private:
    struct State;

    explicit OutdoorBackground(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
