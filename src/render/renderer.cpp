#include "mm6r/render/renderer.h"

#include "mm6r/core/log.h"

#include <bgfx/bgfx.h>

#include <string>

namespace mm6r::render {

using core::makeError;
using core::Result;

namespace {

constexpr bgfx::ViewId kMainView = 0;
constexpr u32 kResetFlags = BGFX_RESET_VSYNC;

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

void Renderer::resize(IVec2 pixelSize) {
    m_size = pixelSize;
    bgfx::reset(static_cast<u32>(pixelSize.x), static_cast<u32>(pixelSize.y), kResetFlags);
}

void Renderer::beginFrame(u32 rgba) const {
    bgfx::setViewClear(kMainView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, rgba, 1.0f, 0);
    bgfx::setViewRect(kMainView, 0, 0, static_cast<u16>(m_size.x), static_cast<u16>(m_size.y));
    // In submission order: backgrounds such as the sky are drawn first.
    bgfx::setViewMode(kMainView, bgfx::ViewMode::Sequential);
    bgfx::touch(kMainView);
    bgfx::dbgTextClear();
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
