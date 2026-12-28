#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/gpu_times.h"

#include <cstddef>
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

// Asked for toTry[from], bgfx starts `took` (it goes down a list of its
// own when the one asked does not start): its index in `toTry`, from `from`
// on; nullopt if it is none of those (then it is not to be used).
[[nodiscard]] std::optional<std::size_t> startedAmong(const std::vector<GraphicsApi>& toTry, std::size_t from,
                                                      GraphicsApi took);

// The name of `api` as the log gives it.
[[nodiscard]] std::string_view nameOf(GraphicsApi api);

// A graphics card of the system: its name, maker's and device's numbers,
// memory of its own and driver's version (empty if unknown).
struct GraphicsCard {
    std::string name;
    u16 vendor = 0;
    u16 device = 0;
    std::size_t memoryMb = 0;
    std::string driver;
};

// The graphics cards of the system, for the log and crash reports
// (Windows; empty elsewhere).
[[nodiscard]] std::vector<GraphicsCard> graphicsCards();

// The card of --card=N: the N-th of `cards` from 1, as the log lists them;
// nullopt for any other text.
[[nodiscard]] std::optional<GraphicsCard> cardNumbered(std::string_view text,
                                                       const std::vector<GraphicsCard>& cards);

// `card` as a line of the log: "name (vendor:device), N MB, driver x".
[[nodiscard]] std::string describe(const GraphicsCard& card);

// The card drawing, by the numbers the graphics API gives: the one of
// `cards` with both; with no device's number (OpenGL), the first of that
// maker, "name (vendor)"; else the numbers alone.
[[nodiscard]] std::string cardInUse(u16 vendor, u16 device, const std::vector<GraphicsCard>& cards);

// Owns the bgfx context for one window.
class Renderer {
public:
    // Tries the APIs of graphicsApisToTry(wanted) in turn, the log saying
    // which does not start; on `card` if given (Direct3D and Vulkan; under
    // OpenGL the driver chooses).
    static core::Result<std::unique_ptr<Renderer>>
    create(const platform::Window& window, GraphicsApi wanted = GraphicsApi::Any,
           const std::optional<GraphicsCard>& card = std::nullopt);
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

    // Whether the graphics card's time of each view is measured (bgfx's
    // profiler: a little of its time too; not under Direct3D 12, which it
    // slows down a hundredfold), and what the last frame measured took of it
    // with its draw calls (the whole frame's time alone while off; nothing of
    // the time where the graphics API has no timer).
    static void measureGpu(bool on);
    [[nodiscard]] static GpuTimes gpuTimes();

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
    // The card drawing (cardInUse of the system's cards).
    [[nodiscard]] static std::string cardName();

private:
    static core::Result<std::unique_ptr<Renderer>> prepared(IVec2 size);
    explicit Renderer(IVec2 size) : m_gameSize(size), m_size(size) {}

    IVec2 m_gameOrigin{0};
    IVec2 m_gameSize{0};
    IVec2 m_size;
};

} // namespace mm6r::render
