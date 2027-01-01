#include "mm6r/render/renderer.h"

#include "mm6r/core/log.h"
#include "mm6r/core/png.h"
#include "mm6r/platform/crash.h"
#include "mm6r/shaders/imgui.h"

#include <bgfx/bgfx.h>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdlib>
#include <format>
#include <fstream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "draw_series.h"
#include "shader_program.h"
#include "views.h"

namespace mm6r::render {

using core::makeError;
using core::Result;

namespace {

// The most the anisotropic filtering of the world's textures takes.
constexpr u32 kResetFlags = BGFX_RESET_VSYNC | BGFX_RESET_MAXANISOTROPY;

// The picture the world is drawn into (with its depth), the game rect's
// size, and what copies it to the window.
struct Scene {
    bgfx::FrameBufferHandle frame = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle colour = BGFX_INVALID_HANDLE;
    IVec2 size{0};
    bgfx::ProgramHandle copy = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout layout;
};

Scene& scene() {
    static Scene instance;
    return instance;
}

// The world's picture asked for (Renderer::captureScene): copied at the
// end of the frame asked in, read back when bgfx says, then given once.
struct SceneCapture {
    bool asked = false;
    bool last = false; // of the frame before
    bool reading = false;
    bgfx::TextureHandle copy = BGFX_INVALID_HANDLE;
    IVec2 size{0};
    u32 readyFrame = 0;
    std::vector<u8> bytes;
    std::optional<core::Image> image;
};

SceneCapture& sceneCapture() {
    static SceneCapture instance;
    return instance;
}

// The scene's picture made anew at `size` when it is of another size.
void sizeScene(IVec2 size) {
    auto& s = scene();
    if (s.size == size && bgfx::isValid(s.frame)) {
        return;
    }
    if (bgfx::isValid(s.frame)) {
        bgfx::destroy(s.frame);
    }
    const auto width = static_cast<u16>(std::max(1, size.x));
    const auto height = static_cast<u16>(std::max(1, size.y));
    constexpr u64 kClamp = BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
    s.colour =
        bgfx::createTexture2D(width, height, false, 1, bgfx::TextureFormat::BGRA8, BGFX_TEXTURE_RT | kClamp);
    const std::array<bgfx::TextureHandle, 2> attachments{
        s.colour, bgfx::createTexture2D(width, height, false, 1, bgfx::TextureFormat::D24S8,
                                        BGFX_TEXTURE_RT_WRITE_ONLY | kClamp)};
    s.frame = bgfx::createFrameBuffer(static_cast<u8>(attachments.size()), attachments.data(), true);
    s.size = size;
}

// Draws the scene's picture over the game rect `size` at `origin`.
void copyScene(IVec2 origin, IVec2 size) {
    const auto& s = scene();
    struct Vertex {
        float x, y, u, v;
        u32 abgr;
    };
    if (bgfx::getAvailTransientVertexBuffer(6, s.layout) < 6) {
        return;
    }
    const glm::mat4 projection = glm::ortho(0.0f, 1.0f, 1.0f, 0.0f);
    bgfx::setViewName(kSceneCopyView, "scene");
    bgfx::setViewRect(kSceneCopyView, static_cast<u16>(origin.x), static_cast<u16>(origin.y),
                      static_cast<u16>(size.x), static_cast<u16>(size.y));
    bgfx::setViewTransform(kSceneCopyView, nullptr, glm::value_ptr(projection));
    // The window keeps an alpha of 1, cleared so and never written: Vulkan's
    // swap chain gives it to the desktop, which would show what lies under
    // the game where it is less (bgfx picks a composite alpha that is not
    // opaque when it can).
    bgfx::setViewClear(kSceneCopyView, BGFX_CLEAR_COLOR, 0x000000FF, 1.0f, 0);
    bgfx::TransientVertexBuffer vertices;
    bgfx::allocTransientVertexBuffer(&vertices, 6, s.layout);
    // Read upside down where its rows run from the bottom up.
    const float top = sceneFromBottom() ? 1.0f : 0.0f;
    const float bottom = 1.0f - top;
    const std::array<Vertex, 6> corners{{{.x = 0, .y = 0, .u = 0, .v = top, .abgr = ~0U},
                                         {.x = 1, .y = 0, .u = 1, .v = top, .abgr = ~0U},
                                         {.x = 1, .y = 1, .u = 1, .v = bottom, .abgr = ~0U},
                                         {.x = 0, .y = 0, .u = 0, .v = top, .abgr = ~0U},
                                         {.x = 1, .y = 1, .u = 1, .v = bottom, .abgr = ~0U},
                                         {.x = 0, .y = 1, .u = 0, .v = bottom, .abgr = ~0U}}};
    std::ranges::copy(corners, reinterpret_cast<Vertex*>(vertices.data));
    bgfx::setState(BGFX_STATE_WRITE_RGB);
    bgfx::setTexture(0, s.sampler, s.colour, BGFX_SAMPLER_POINT);
    bgfx::setVertexBuffer(0, &vertices);
    render::submit(kSceneCopyView, s.copy);
}

// What bgfx calls back: fatal errors to the log, and frames asked for to PNG
// files; no shader cache, profiling or video capture.
class Callback final : public bgfx::CallbackI {
public:
    std::atomic<bool> captured{false};

    void fatal(const char* filePath, uint16_t line, bgfx::Fatal::Enum code, const char* text) override {
        if (code != bgfx::Fatal::DebugCheck) {
            // The crash report says what (a shader that does not compile).
            platform::crashWith(std::format("bgfx: {} ({}:{})", text, filePath, line));
        }
        core::logger("render")->critical("bgfx: {} ({}:{})", text, filePath, line);
    }
    void traceVargs(const char* /*filePath*/, uint16_t /*line*/, const char* /*format*/,
                    va_list /*args*/) override {}
    void profilerBegin(const char* /*name*/, uint32_t /*abgr*/, const char* /*filePath*/,
                       uint16_t /*line*/) override {}
    void profilerBeginLiteral(const char* /*name*/, uint32_t /*abgr*/, const char* /*filePath*/,
                              uint16_t /*line*/) override {}
    void profilerEnd() override {}
    uint32_t cacheReadSize(uint64_t /*id*/) override { return 0; }
    bool cacheRead(uint64_t /*id*/, void* /*data*/, uint32_t /*size*/) override { return false; }
    void cacheWrite(uint64_t /*id*/, const void* /*data*/, uint32_t /*size*/) override {}
    void screenShot(const char* filePath, uint32_t width, uint32_t height, uint32_t pitch, const void* data,
                    uint32_t /*size*/, bool yflip) override {
        core::Image image(width, height);
        const auto* bytes = static_cast<const u8*>(data);
        for (u32 y = 0; y < height; ++y) {
            const auto* row = bytes + (std::size_t{yflip ? height - 1 - y : y} * pitch);
            for (u32 x = 0; x < width; ++x) {
                const auto* bgra = row + (std::size_t{x} * 4);
                image.at(x, y) = {.r = bgra[2], .g = bgra[1], .b = bgra[0], .a = 255};
            }
        }
        const auto png = core::encodePng(image);
        std::ofstream(filePath, std::ios::binary)
            .write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
        captured = true;
    }
    void captureBegin(uint32_t /*width*/, uint32_t /*height*/, uint32_t /*pitch*/,
                      bgfx::TextureFormat::Enum /*format*/, bool /*yflip*/) override {}
    void captureEnd() override {}
    void captureFrame(const void* /*data*/, uint32_t /*size*/) override {}
};

Callback& callback() {
    static Callback instance;
    return instance;
}

bgfx::RendererType::Enum bgfxType(GraphicsApi api) {
    switch (api) {
    case GraphicsApi::Direct3D12:
        return bgfx::RendererType::Direct3D12;
    case GraphicsApi::Direct3D11:
        return bgfx::RendererType::Direct3D11;
    case GraphicsApi::Vulkan:
        return bgfx::RendererType::Vulkan;
    case GraphicsApi::OpenGL:
        return bgfx::RendererType::OpenGL;
    case GraphicsApi::Metal:
        return bgfx::RendererType::Metal;
    case GraphicsApi::Any:
        break;
    }
    return bgfx::RendererType::Count;
}

// The API of bgfx's `type`; Any for one mm6r does not draw with.
GraphicsApi apiOf(bgfx::RendererType::Enum type) {
    switch (type) {
    case bgfx::RendererType::Direct3D12:
        return GraphicsApi::Direct3D12;
    case bgfx::RendererType::Direct3D11:
        return GraphicsApi::Direct3D11;
    case bgfx::RendererType::Vulkan:
        return GraphicsApi::Vulkan;
    case bgfx::RendererType::OpenGL:
        return GraphicsApi::OpenGL;
    case bgfx::RendererType::Metal:
        return GraphicsApi::Metal;
    default:
        return GraphicsApi::Any;
    }
}

bool initBgfx(bgfx::RendererType::Enum backend, const platform::NativeWindow& native, IVec2 size,
              const std::optional<GraphicsCard>& card) {
    bgfx::Init init;
    init.type = backend;
    if (card) {
        init.vendorId = card->vendor;
        init.deviceId = card->device;
    }
    init.platformData.nwh = native.window;
    init.platformData.ndt = native.display;
    init.platformData.type = native.kind == platform::NativeWindow::Kind::Wayland
                                 ? bgfx::NativeWindowHandleType::Wayland
                                 : bgfx::NativeWindowHandleType::Default;
    init.resolution.width = static_cast<u32>(size.x);
    init.resolution.height = static_cast<u32>(size.y);
    init.resolution.reset = kResetFlags;
    // bgfx's own default. bgfx is built with a latency of 16 for the sake of
    // its Vulkan descriptor sets (conan/profiles); asked for no number, it
    // would keep that many frames in flight.
    init.resolution.maxFrameLatency = 3;
    init.callback = &callback();
    return bgfx::init(init);
}

} // namespace

bgfx::TextureHandle sceneTexture() {
    return bgfx::isValid(scene().frame) ? scene().colour : bgfx::TextureHandle{bgfx::kInvalidHandle};
}

bool sceneFromBottom() {
    return bgfx::getCaps()->originBottomLeft;
}

Result<std::unique_ptr<Renderer>> Renderer::create(const platform::Window& window, GraphicsApi wanted,
                                                   const std::optional<GraphicsCard>& card) {
    auto native = window.nativeWindow();
    if (!native) {
        return native.error();
    }
    const IVec2 size = window.pixelSize();
    const auto log = core::logger("render");
    for (const auto& listed : graphicsCards()) {
        log->info("graphics card: {}", describe(listed));
    }
    const auto apis = graphicsApisToTry(wanted);
    for (std::size_t i = 0; i < apis.size(); ++i) {
        if (!initBgfx(bgfxType(apis[i]), native.value(), size, card)) {
            log->warn("graphics: {} does not start", nameOf(apis[i]));
            continue;
        }
        // bgfx goes down its own list when the API asked does not start:
        // the one it took is used if it is one of those left to try (the
        // same order on Windows), else it is shut down, and the next tried.
        const auto took = apiOf(bgfx::getRendererType());
        const auto started = startedAmong(apis, i, took);
        if (!started) {
            log->warn("graphics: {} does not start ({} instead, not to be used)", nameOf(apis[i]),
                      Renderer::backendName());
            bgfx::shutdown();
            continue;
        }
        for (std::size_t skipped = i; skipped < *started; ++skipped) {
            log->warn("graphics: {} does not start", nameOf(apis[skipped]));
        }
        if (card && took == GraphicsApi::OpenGL) {
            log->warn("graphics: under OpenGL the driver chooses the card, not --card");
        }
        return prepared(size);
    }
    return makeError("no graphics API starts", std::string(nameOf(wanted)));
}

Result<std::unique_ptr<Renderer>> Renderer::createWithoutWindow(IVec2 size) {
    if (!initBgfx(bgfx::RendererType::Noop, {}, size, std::nullopt)) {
        return makeError("bgfx::init failed");
    }
    return prepared(size);
}

void Renderer::measureGpu(bool on) {
    // Direct3D 12 waits for the card on bgfx's timers of each view (a frame of
    // 16 ms took 1.5 s on an RTX 5080, bgfx 1.129): there the whole frame's
    // time alone, which needs no profiler.
    const bool views = on && bgfx::getRendererType() != bgfx::RendererType::Direct3D12;
    bgfx::setDebug(BGFX_DEBUG_TEXT | (views ? BGFX_DEBUG_PROFILER : 0U));
}

GpuTimes Renderer::gpuTimes() {
    const bgfx::Stats* stats = bgfx::getStats();
    if (stats->gpuTimerFreq <= 0) {
        return {.draws = stats->numDraw};
    }
    const auto seconds = [stats](i64 begin, i64 end) {
        return static_cast<double>(end - begin) / static_cast<double>(stats->gpuTimerFreq);
    };
    std::vector<ViewTime> views;
    views.reserve(stats->numViews);
    for (u16 i = 0; i < stats->numViews; ++i) {
        const auto& view = stats->viewStats[i];
        views.push_back({.view = view.view, .seconds = seconds(view.gpuTimeBegin, view.gpuTimeEnd)});
    }
    return groupViews(views, stats->numDraw, seconds(stats->gpuTimeBegin, stats->gpuTimeEnd));
}

// bgfx begun: what every frame needs.
Result<std::unique_ptr<Renderer>> Renderer::prepared(IVec2 size) {
    bgfx::setDebug(BGFX_DEBUG_TEXT);
    auto copy = loadProgram(shaders::kShader_vs_imgui, shaders::kShader_fs_imgui);
    if (!copy) {
        bgfx::shutdown();
        return copy.error();
    }
    auto& s = scene();
    s.copy = copy.value();
    s.sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    s.layout.begin()
        .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();
    auto renderer = std::unique_ptr<Renderer>(new Renderer(size));
    core::logger("render")->info("graphics API: {}, card {}", Renderer::backendName(), Renderer::cardName());
    return renderer;
}

Renderer::~Renderer() {
    auto& s = scene();
    if (bgfx::isValid(s.frame)) {
        bgfx::destroy(s.frame);
    }
    bgfx::destroy(s.sampler);
    bgfx::destroy(s.copy);
    s = Scene{};
    if (auto& capture = sceneCapture(); bgfx::isValid(capture.copy)) {
        bgfx::destroy(capture.copy);
    }
    sceneCapture() = SceneCapture{};
    bgfx::shutdown();
}

void Renderer::setGameRect(IVec2 origin, IVec2 size) {
    m_gameOrigin = origin;
    m_gameSize = size;
}

void Renderer::resize(IVec2 pixelSize) {
    // Each reset makes the swap chain anew, and with Vulkan the full screen
    // window blinks to the desktop: none for a size that did not change (the
    // window gives one such as it goes full screen at the start).
    if (pixelSize == m_size) {
        return;
    }
    core::logger("render")->info("window resized: {}x{} to {}x{}", m_size.x, m_size.y, pixelSize.x,
                                 pixelSize.y);
    m_size = pixelSize;
    m_gameOrigin = IVec2(0);
    m_gameSize = pixelSize;
    bgfx::reset(static_cast<u32>(pixelSize.x), static_cast<u32>(pixelSize.y), kResetFlags);
}

void Renderer::beginFrame(u32 rgba) const {
    // The world into the scene's picture, then that to the game rect, the
    // interface over it.
    sizeScene(m_gameSize);
    bgfx::setViewFrameBuffer(kWorldView, scene().frame);
    bgfx::setViewClear(kWorldView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, rgba, 1.0f, 0);
    bgfx::setViewRect(kWorldView, 0, 0, static_cast<u16>(m_gameSize.x), static_cast<u16>(m_gameSize.y));
    for (const bgfx::ViewId after : {kWorldSpriteView, kWorldFlameView, kWorldSmokeView, kWorldBallView}) {
        bgfx::setViewFrameBuffer(after, scene().frame);
        bgfx::setViewClear(after, BGFX_CLEAR_NONE);
        bgfx::setViewRect(after, 0, 0, static_cast<u16>(m_gameSize.x), static_cast<u16>(m_gameSize.y));
    }
    copyScene(m_gameOrigin, m_gameSize);
    // The bars round the game's rect, black: before it and after it, across
    // or down the window (empty when the game has all of it).
    const IVec2 after = m_gameOrigin + m_gameSize;
    const bool sides = m_gameSize.y == m_size.y;
    const std::array<std::array<int, 4>, 2> bars{{
        sides ? std::array<int, 4>{0, 0, m_gameOrigin.x, m_size.y}
              : std::array<int, 4>{0, 0, m_size.x, m_gameOrigin.y},
        sides ? std::array<int, 4>{after.x, 0, m_size.x - after.x, m_size.y}
              : std::array<int, 4>{0, after.y, m_size.x, m_size.y - after.y},
    }};
    for (std::size_t n = 0; n < bars.size(); ++n) {
        const auto view = static_cast<bgfx::ViewId>(kFirstBarView + n);
        const auto& [x, y, w, h] = bars.at(n);
        bgfx::setViewRect(view, static_cast<u16>(x), static_cast<u16>(y), static_cast<u16>(std::max(0, w)),
                          static_cast<u16>(std::max(0, h)));
        bgfx::setViewClear(view, BGFX_CLEAR_COLOR, 0x000000FF, 1.0f, 0);
        bgfx::touch(view);
    }
    // In submission order: backgrounds such as the sky are drawn first.
    for (const bgfx::ViewId world :
         {kWorldView, kWorldSpriteView, kWorldFlameView, kWorldSmokeView, kWorldBallView}) {
        bgfx::setViewMode(world, bgfx::ViewMode::Sequential);
        bgfx::touch(world);
    }
    bgfx::dbgTextClear();
}

void Renderer::captureFrame(const std::filesystem::path& file) {
    callback().captured = false;
    bgfx::requestScreenShot(BGFX_INVALID_HANDLE, file.string().c_str());
}

bool Renderer::frameCaptured() {
    return callback().captured;
}

void Renderer::captureScene() {
    sceneCapture().asked = true;
    sceneCapture().last = false;
}

void Renderer::captureLastScene() {
    sceneCapture().asked = true;
    sceneCapture().last = true;
}

std::optional<core::Image> Renderer::takeScene() {
    return std::exchange(sceneCapture().image, std::nullopt);
}

void Renderer::endFrame() {
    auto& capture = sceneCapture();
    const auto& s = scene();
    constexpr u64 kReadable = BGFX_CAPS_TEXTURE_BLIT | BGFX_CAPS_TEXTURE_READ_BACK;
    if (std::exchange(capture.asked, false) && !capture.reading && bgfx::isValid(s.colour) &&
        (bgfx::getCaps()->supported & kReadable) == kReadable) {
        const auto width = static_cast<u16>(std::max(1, s.size.x));
        const auto height = static_cast<u16>(std::max(1, s.size.y));
        capture.copy = bgfx::createTexture2D(width, height, false, 1, bgfx::TextureFormat::BGRA8,
                                             BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
        capture.size = {width, height};
        // After the world is drawn and copied to the window, or before it is
        // drawn over the frame before.
        bgfx::blit(capture.last ? kLastSceneView : kCanvasView, capture.copy, 0, 0, s.colour);
        if (capture.last) {
            bgfx::touch(kLastSceneView);
        }
        capture.bytes.assign(std::size_t{width} * height * 4, 0);
        capture.readyFrame = bgfx::readTexture(capture.copy, capture.bytes.data());
        capture.reading = true;
    }
    const u32 frame = bgfx::frame();
    if (capture.reading && frame >= capture.readyFrame) {
        const auto width = static_cast<u32>(capture.size.x);
        const auto height = static_cast<u32>(capture.size.y);
        core::Image image(width, height);
        const bool fromBottom = sceneFromBottom();
        for (u32 y = 0; y < height; ++y) {
            const auto* row =
                capture.bytes.data() + (std::size_t{fromBottom ? height - 1 - y : y} * width * 4);
            for (u32 x = 0; x < width; ++x) {
                const auto* bgra = row + (std::size_t{x} * 4);
                image.at(x, y) = {.r = bgra[2], .g = bgra[1], .b = bgra[0], .a = 255};
            }
        }
        capture.image = std::move(image);
        capture.reading = false;
        bgfx::destroy(capture.copy);
        capture.copy = BGFX_INVALID_HANDLE;
    }
}

void Renderer::text(IVec2 cell, std::string_view line) {
    // Attribute: background colour in the high nibble, foreground in the low.
    constexpr u8 kWhiteOnDarkGrey = 0x8f;
    if (cell.x < 0 || cell.y < 0) {
        return;
    }
    const std::string copy(line);
    bgfx::dbgTextPrintf(static_cast<u16>(cell.x), static_cast<u16>(cell.y), kWhiteOnDarkGrey, "%s",
                        copy.c_str());
}

void Renderer::clearFrame(u32 rgba) const {
    beginFrame(rgba);
    endFrame();
}

std::string_view Renderer::backendName() {
    return bgfx::getRendererName(bgfx::getRendererType());
}

std::string Renderer::cardName() {
    const auto* caps = bgfx::getCaps();
    return cardInUse(caps->vendorId, caps->deviceId, graphicsCards());
}

} // namespace mm6r::render
