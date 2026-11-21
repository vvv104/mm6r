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

// What IndoorScene::draw shows.
struct IndoorDrawOptions {
    double seconds = 0.0; // since the map was loaded: frame of animated textures
    // Sectors to draw (see visibleSectors); null or empty: every sector.
    const std::vector<bool>* sectors = nullptr;
    bool textured = true;   // faces with their textures
    bool wireframe = false; // face outlines
    bool portals = false;   // portal outlines, also through walls
};

// An indoor map on the GPU: per mesh batch one vertex buffer, index buffers
// for triangles and outlines, and one texture (one per frame for animated
// textures); drawn sector by sector in the world view (0) with the original look: point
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

    // Between Renderer::beginFrame and Renderer::endFrame.
    void draw(const Camera& camera, IVec2 viewport, const IndoorDrawOptions& options);

    [[nodiscard]] std::size_t batchCount() const;
    [[nodiscard]] std::size_t triangleCount() const;
    // Of the last draw: draw calls and triangles submitted.
    [[nodiscard]] std::size_t drawnCalls() const;
    [[nodiscard]] std::size_t drawnTriangles() const;

private:
    struct State;

    explicit IndoorScene(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
