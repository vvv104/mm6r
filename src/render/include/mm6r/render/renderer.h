#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/platform/window.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>

namespace mm6r::render {

// Owns the bgfx context for one window.
class Renderer {
public:
    static core::Result<std::unique_ptr<Renderer>> create(const platform::Window& window);
    // One without a window that draws nothing (bgfx's Noop), for tests of
    // what needs a Renderer.
    static core::Result<std::unique_ptr<Renderer>> createWithoutWindow(IVec2 size);
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void resize(IVec2 pixelSize);

    // Where in the window the game is drawn (the world's view; the canvas is
    // given it too); the rest of the window is cleared black. All of it by
    // default.
    void setGameRect(IVec2 origin, IVec2 size);

    // Starts a frame cleared to `rgba` (0xRRGGBBAA); layers draw after it.
    void beginFrame(u32 rgba) const;
    // Submits the frame.
    static void endFrame();

    // A line of plain ASCII text over the frame in the built-in debug font,
    // from character cell `cell` (columns of 8 pixels, rows of 16), white on
    // a dark band. Between beginFrame and endFrame; until the overlay UI (M7).
    static void text(IVec2 cell, std::string_view line);

    // Draws an empty frame cleared to `rgba`.
    void clearFrame(u32 rgba) const;

    // Saves the next frame submitted as a PNG file at `file` (for checks of
    // the image; it is written a frame or two later). Whether one was saved
    // since the last request: `frameCaptured`.
    static void captureFrame(const std::filesystem::path& file);
    [[nodiscard]] static bool frameCaptured();

    // Copies the picture of the world (without the interface over it) of
    // the frame being made; it is read back a frame or two later, and
    // `takeScene` gives it once (nothing before, nor where the graphics API
    // cannot read a texture back).
    static void captureScene();
    // The same, but of the world as the frame before showed it: the party is
    // on another map already, and the map it left is asked for.
    static void captureLastScene();
    [[nodiscard]] static std::optional<core::Image> takeScene();

    // Name of the graphics API in use ("Direct3D 12", "Vulkan", "Metal"...).
    [[nodiscard]] static std::string_view backendName();

private:
    static core::Result<std::unique_ptr<Renderer>> prepared(IVec2 size);
    explicit Renderer(IVec2 size) : m_gameSize(size), m_size(size) {}

    IVec2 m_gameOrigin{0};
    IVec2 m_gameSize{0};
    IVec2 m_size;
};

} // namespace mm6r::render
