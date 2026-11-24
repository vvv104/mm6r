#include "mm6r/render/renderer.h"

#include "mm6r/core/log.h"
#include "mm6r/core/png.h"

#include <bgfx/bgfx.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <string>

namespace mm6r::render {

using core::makeError;
using core::Result;

namespace {

constexpr bgfx::ViewId kMainView = 0;
// The two views that clear the black bars round the game (after the UI's).
constexpr bgfx::ViewId kFirstBarView = 3;
constexpr u32 kResetFlags = BGFX_RESET_VSYNC;

// What bgfx calls back: fatal errors to the log, and frames asked for to PNG
// files; no shader cache, profiling or video capture.
class Callback final : public bgfx::CallbackI {
public:
    std::atomic<bool> captured{false};

    void fatal(const char* filePath, uint16_t line, bgfx::Fatal::Enum code, const char* text) override {
        core::logger("render")->critical("bgfx: {} ({}:{})", text, filePath, line);
        if (code != bgfx::Fatal::DebugCheck) {
            std::abort();
        }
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

// Graphics API tried first on each platform; bgfx picks another one if it
// is unavailable.
constexpr bgfx::RendererType::Enum preferredBackend() {
#if defined(_WIN32)
    return bgfx::RendererType::Direct3D12;
#elif defined(__APPLE__)
    return bgfx::RendererType::Metal;
#else
    return bgfx::RendererType::Vulkan;
#endif
}

bool initBgfx(bgfx::RendererType::Enum backend, const platform::NativeWindow& native, IVec2 size) {
    bgfx::Init init;
    init.type = backend;
    init.platformData.nwh = native.window;
    init.platformData.ndt = native.display;
    init.platformData.type = native.kind == platform::NativeWindow::Kind::Wayland
                                 ? bgfx::NativeWindowHandleType::Wayland
                                 : bgfx::NativeWindowHandleType::Default;
    init.resolution.width = static_cast<u32>(size.x);
    init.resolution.height = static_cast<u32>(size.y);
    init.resolution.reset = kResetFlags;
    init.callback = &callback();
    return bgfx::init(init);
}

} // namespace

Result<std::unique_ptr<Renderer>> Renderer::create(const platform::Window& window) {
    auto native = window.nativeWindow();
    if (!native) {
        return native.error();
    }
    const IVec2 size = window.pixelSize();
    if (!initBgfx(preferredBackend(), native.value(), size)) {
        core::logger("render")->warn("preferred graphics API unavailable, letting bgfx choose");
        if (!initBgfx(bgfx::RendererType::Count, native.value(), size)) {
            return makeError("bgfx::init failed");
        }
    }
    bgfx::setDebug(BGFX_DEBUG_TEXT);
    auto renderer = std::unique_ptr<Renderer>(new Renderer(size));
    core::logger("render")->info("graphics API: {}", Renderer::backendName());
    return renderer;
}

Renderer::~Renderer() {
    bgfx::shutdown();
}

void Renderer::setGameRect(IVec2 origin, IVec2 size) {
    m_gameOrigin = origin;
    m_gameSize = size;
}

void Renderer::resize(IVec2 pixelSize) {
    m_size = pixelSize;
    m_gameOrigin = IVec2(0);
    m_gameSize = pixelSize;
    bgfx::reset(static_cast<u32>(pixelSize.x), static_cast<u32>(pixelSize.y), kResetFlags);
}

void Renderer::beginFrame(u32 rgba) const {
    bgfx::setViewClear(kMainView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, rgba, 1.0f, 0);
    bgfx::setViewRect(kMainView, static_cast<u16>(m_gameOrigin.x), static_cast<u16>(m_gameOrigin.y),
                      static_cast<u16>(m_gameSize.x), static_cast<u16>(m_gameSize.y));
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
    bgfx::setViewMode(kMainView, bgfx::ViewMode::Sequential);
    bgfx::touch(kMainView);
    bgfx::dbgTextClear();
}

void Renderer::captureFrame(const std::filesystem::path& file) {
    callback().captured = false;
    bgfx::requestScreenShot(BGFX_INVALID_HANDLE, file.string().c_str());
}

bool Renderer::frameCaptured() {
    return callback().captured;
}

void Renderer::endFrame() {
    bgfx::frame();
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

} // namespace mm6r::render
