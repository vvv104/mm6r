#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/platform/window.h"

#include <memory>
#include <string_view>

namespace mm6r::render {

// Owns the bgfx context for one window.
class Renderer {
public:
    static core::Result<std::unique_ptr<Renderer>> create(const platform::Window& window);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void resize(IVec2 pixelSize);

    // Starts a frame cleared to `rgba` (0xRRGGBBAA); layers draw after it.
    void beginFrame(u32 rgba) const;
    // Submits the frame.
    static void endFrame();

    // Draws an empty frame cleared to `rgba`.
    void clearFrame(u32 rgba) const;

    // Name of the graphics API in use ("Direct3D 12", "Vulkan", "Metal"...).
    [[nodiscard]] static std::string_view backendName();

private:
    explicit Renderer(IVec2 size) : m_size(size) {}

    IVec2 m_size;
};

} // namespace mm6r::render
