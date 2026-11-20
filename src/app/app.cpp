#include "mm6r/app/app.h"

#include "mm6r/core/log.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/renderer.h"

namespace mm6r::app {

namespace {

constexpr u32 kClearColor = 0x1a2433ff;

} // namespace

int run(int /*argc*/, char** /*argv*/) {
    const auto log = core::logger("app");

    auto platform = platform::Platform::create();
    if (!platform) {
        log->critical("{}: {}", platform.error().message, platform.error().context);
        return 1;
    }
    auto window = platform::Window::create({.title = "mm6r"});
    if (!window) {
        log->critical("{}: {}", window.error().message, window.error().context);
        return 1;
    }
    auto renderer = render::Renderer::create(*window.value());
    if (!renderer) {
        log->critical("{}: {}", renderer.error().message, renderer.error().context);
        return 1;
    }

    bool running = true;
    while (running) {
        while (const auto event = platform::pollEvent()) {
            switch (event->type) {
            case platform::Event::Type::Quit:
                running = false;
                break;
            case platform::Event::Type::KeyDown:
                running = running && event->key != platform::Key::Escape;
                break;
            case platform::Event::Type::Resized:
                renderer.value()->resize(event->size);
                break;
            default:
                break;
            }
        }
        renderer.value()->clearFrame(kClearColor);
    }
    return 0;
}

} // namespace mm6r::app
