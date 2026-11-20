#include "mm6r/platform/window.h"

#include <SDL3/SDL.h>

#include <bit>
#include <cstdint>
#include <string_view>

namespace mm6r::platform {

using core::makeError;
using core::Result;

Result<std::unique_ptr<Platform>> Platform::create() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return makeError("SDL_Init failed", SDL_GetError());
    }
    return std::unique_ptr<Platform>(new Platform());
}

Platform::~Platform() {
    SDL_Quit();
}

Result<std::unique_ptr<Window>> Window::create(const WindowDesc& desc) {
    SDL_Window* window = SDL_CreateWindow(desc.title.c_str(), desc.size.x, desc.size.y,
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (window == nullptr) {
        return makeError("SDL_CreateWindow failed", SDL_GetError());
    }
    return std::unique_ptr<Window>(new Window(window));
}

Window::~Window() {
    SDL_DestroyWindow(m_window);
}

std::optional<Event> pollEvent() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        switch (event.type) {
        case SDL_EVENT_QUIT:
        case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
            return Event{.type = Event::Type::Quit};
        case SDL_EVENT_KEY_DOWN:
            return Event{.type = Event::Type::KeyDown,
                         .key = event.key.key == SDLK_ESCAPE ? Key::Escape : Key::Unknown};
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            return Event{.type = Event::Type::Resized, .size = {event.window.data1, event.window.data2}};
        default:
            break;
        }
    }
    return std::nullopt;
}

IVec2 Window::pixelSize() const {
    IVec2 size{};
    SDL_GetWindowSizeInPixels(m_window, &size.x, &size.y);
    return size;
}

Result<NativeWindow> Window::nativeWindow() const {
    const SDL_PropertiesID props = SDL_GetWindowProperties(m_window);
    NativeWindow native;
#if defined(SDL_PLATFORM_WIN32)
    native.window = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#elif defined(SDL_PLATFORM_MACOS)
    native.window = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, nullptr);
#elif defined(SDL_PLATFORM_LINUX)
    const std::string_view driver = SDL_GetCurrentVideoDriver();
    if (driver == "wayland") {
        native.kind = NativeWindow::Kind::Wayland;
        native.window = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER, nullptr);
        native.display = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WAYLAND_DISPLAY_POINTER, nullptr);
    } else if (driver == "x11") {
        const auto id = SDL_GetNumberProperty(props, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0);
        // bgfx takes the X11 window id in a pointer-sized field.
        native.window = std::bit_cast<void*>(static_cast<std::uintptr_t>(id));
        native.display = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
    }
#endif
    if (native.window == nullptr) {
        return makeError("no native window handle for this platform", SDL_GetCurrentVideoDriver());
    }
    return native;
}

} // namespace mm6r::platform
