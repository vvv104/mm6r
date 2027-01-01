#include "mm6r/core/image.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <SDL3/SDL.h>
#include <bgfx/bgfx.h>
#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

using namespace mm6r;

// Drawn by the card itself (Direct3D 12, a window never shown): on cards
// other than NVIDIA's a long series of like draws took away what came after.
#if defined(_WIN32)
TEST_CASE("render: what is drawn after a long series of like draws is seen") {
    REQUIRE(SDL_Init(SDL_INIT_VIDEO));
    constexpr int kSide = 256;
    SDL_Window* window = SDL_CreateWindow("", kSide, kSide, SDL_WINDOW_HIDDEN);
    REQUIRE(window != nullptr);
    bgfx::Init init;
    init.platformData.nwh =
        SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
    init.type = bgfx::RendererType::Direct3D12;
    init.resolution.width = kSide;
    init.resolution.height = kSide;
    init.resolution.reset = 0;
    if (!bgfx::init(init)) {
        SDL_DestroyWindow(window);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        MESSAGE("no graphics card to draw with: skipped");
        return;
    }
    {
        constexpr bgfx::ViewId kCanvas = 108; // the interface's view (src/render/views.h)
        constexpr bgfx::ViewId kAfter = 110;
        auto canvas = render::Canvas::create();
        REQUIRE(canvas);
        core::Image red(2, 2);
        for (auto& pixel : red.pixels()) {
            pixel = {.r = 255, .g = 0, .b = 0, .a = 255};
        }
        const render::Texture picture(red, render::Texture::Filter::Point);
        const auto target =
            bgfx::createTexture2D(kSide, kSide, false, 1, bgfx::TextureFormat::BGRA8, BGFX_TEXTURE_RT);
        const auto back = bgfx::createTexture2D(kSide, kSide, false, 1, bgfx::TextureFormat::BGRA8,
                                                BGFX_TEXTURE_BLIT_DST | BGFX_TEXTURE_READ_BACK);
        const auto frame = bgfx::createFrameBuffer(1, &target, false);
        for (const int count : {10, 63, 64, 65, 66, 127, 128, 129, 200, 1000}) {
            CAPTURE(count);
            bgfx::setViewFrameBuffer(kCanvas, frame);
            bgfx::setViewClear(kCanvas, BGFX_CLEAR_COLOR, 0x000000FF);
            canvas.value()->begin({kSide, kSide});
            const std::array<render::Canvas::Quad, 1> before{
                {{.position = Vec2(20.0f), .size = Vec2(50.0f)}}};
            canvas.value()->draw(picture, before);
            for (int i = 0; i < count; ++i) {
                canvas.value()->fill(Vec2(static_cast<float>(i % 250), 10.0f), Vec2(1.0f), 0xFFFFFFFF);
            }
            const std::array<render::Canvas::Quad, 1> after{
                {{.position = Vec2(100.0f), .size = Vec2(50.0f)}}};
            canvas.value()->draw(picture, after);
            canvas.value()->fill(Vec2(200.0f), Vec2(20.0f), 0x00FF00FF);
            bgfx::blit(kAfter, back, 0, 0, target);
            std::vector<u8> bytes(std::size_t{kSide} * kSide * 4);
            const auto ready = bgfx::readTexture(back, bytes.data());
            while (bgfx::frame() < ready) {
            }
            // Blue, green, red, alpha.
            const auto at = [&](std::size_t x, std::size_t y, std::size_t channel) {
                return static_cast<int>(bytes.at((((y * kSide) + x) * 4) + channel));
            };
            CHECK(at(30, 30, 2) == 255);
            for (int i = 0; i < std::min(count, 250); ++i) {
                CHECK(at(static_cast<std::size_t>(i), 10, 1) == 255);
            }
            CHECK(at(120, 120, 2) == 255);
            CHECK(at(210, 210, 1) == 255);
        }
        bgfx::destroy(frame);
        bgfx::destroy(back);
        bgfx::destroy(target);
    }
    bgfx::shutdown();
    SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}
#endif
