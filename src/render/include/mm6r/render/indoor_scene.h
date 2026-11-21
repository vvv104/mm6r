#pragma once

#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/camera.h"

#include <functional>
#include <memory>
#include <string_view>
#include <vector>

namespace mm6r::render {

// An indoor map on the GPU: one vertex and index buffer and one texture per
// mesh batch (one per frame for animated textures), drawn in the world view (0) with the original look: point
// sampled textures, no lighting yet (05-rendering.md). Needs a live Renderer
// for its whole life.
class IndoorScene {
public:
    // Mip levels of a texture, level 0 first; empty if it cannot be loaded
    // (its batch is not drawn).
    using TextureLoader = std::function<std::vector<core::Image>(std::string_view name)>;

    static core::Result<std::unique_ptr<IndoorScene>> create(const assets::IndoorMesh& mesh,
                                                             const TextureLoader& loadTexture);
    ~IndoorScene();

    IndoorScene(const IndoorScene&) = delete;
    IndoorScene& operator=(const IndoorScene&) = delete;

    // Between Renderer::beginFrame and Renderer::endFrame. `seconds` since
    // the map was loaded picks the frame of animated textures.
    void draw(const Camera& camera, IVec2 viewport, double seconds) const;

    [[nodiscard]] std::size_t batchCount() const;
    [[nodiscard]] std::size_t triangleCount() const;

private:
    struct State;

    explicit IndoorScene(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
