#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <memory>
#include <optional>
#include <string>

struct SDL_Window;

namespace mm6r::platform {

// Keeps the platform layer (SDL) initialized for its lifetime. Create one
// before any window and destroy it after the last one.
class Platform {
public:
    static core::Result<std::unique_ptr<Platform>> create();
    ~Platform();

    Platform(const Platform&) = delete;
    Platform& operator=(const Platform&) = delete;

private:
    Platform() = default;
};

enum class Key { Unknown, Escape };

struct Event {
    enum class Type { Quit, KeyDown, Resized };

    Type type = Type::Quit;
    Key key = Key::Unknown; // KeyDown
    IVec2 size{};           // Resized: new size in pixels
};

// Next pending event of the application, if any. Never blocks. Requires a
// live Platform.
std::optional<Event> pollEvent();

// Native handles the renderer needs to create its swap chain.
struct NativeWindow {
    enum class Kind { Default, Wayland };

    void* window = nullptr;  // HWND, NSWindow*, X11 window id or wl_surface*
    void* display = nullptr; // X11 Display* or wl_display*; null elsewhere
    Kind kind = Kind::Default;
};

struct WindowDesc {
    std::string title;
    IVec2 size{1280, 720};
};

class Window {
public:
    static core::Result<std::unique_ptr<Window>> create(const WindowDesc& desc);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    [[nodiscard]] IVec2 pixelSize() const;
    [[nodiscard]] core::Result<NativeWindow> nativeWindow() const;

private:
    explicit Window(SDL_Window* window) : m_window(window) {}

    SDL_Window* m_window = nullptr;
};

} // namespace mm6r::platform
