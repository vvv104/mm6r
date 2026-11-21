#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/render/camera.h"

#include <memory>
#include <span>

namespace mm6r::render {

// The sky of an outdoor map: a dome centred on the camera, textured with the
// map's sky texture projected from above (a cloud layer), drawn in the world
// view (0) behind everything: it writes no depth and must be drawn before
// the world. Needs a live Renderer for its whole life.
class SkyDome {
public:
    // `levels`: mip levels of the sky texture, level 0 first.
    static core::Result<std::unique_ptr<SkyDome>> create(std::span<const core::Image> levels);
    ~SkyDome();

    SkyDome(const SkyDome&) = delete;
    SkyDome& operator=(const SkyDome&) = delete;

    // Between Renderer::beginFrame and the world; the world view transform is
    // set by the scene drawn after it.
    void draw(const Camera& camera) const;

private:
    struct State;

    explicit SkyDome(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
