#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/platform/window.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::render {

// The graphics APIs mm6r draws with.
enum class GraphicsApi { Any, Direct3D12, Direct3D11, Vulkan, OpenGL, Metal };

// The API of --renderer=<name>: d3d12, d3d11, vulkan, opengl, metal, or auto
// (Any); nullopt for any other name.
[[nodiscard]] std::optional<GraphicsApi> graphicsApiNamed(std::string_view name);

// The APIs tried in turn for `wanted`: it alone, or for Any this platform's
// from the best (Windows: Direct3D 12, Direct3D 11, Vulkan, OpenGL).
[[nodiscard]] std::vector<GraphicsApi> graphicsApisToTry(GraphicsApi wanted);

// The name of `api` as the log gives it.
[[nodiscard]] std::string_view nameOf(GraphicsApi api);

// The graphics cards of the system with their memory and driver, a line
// each, for the log and crash reports (Windows; empty elsewhere).
[[nodiscard]] std::vector<std::string> graphicsCards();

// Owns the bgfx context for one window.
class Renderer {
public:
    // Tries the APIs of graphicsApisToTry(wanted) in turn, the log saying
    // which does not start.
    static core::Result<std::unique_ptr<Renderer>> create(const platform::Window& window,
                                                         GraphicsApi wanted = GraphicsApi::Any);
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
