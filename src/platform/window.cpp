#include "mm6r/platform/window.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_metal.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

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
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (desc.fullscreen) {
        flags |= SDL_WINDOW_FULLSCREEN;
    }
    if (desc.maximized) {
        flags |= SDL_WINDOW_MAXIMIZED;
    }
    if (desc.hidden) {
        flags |= SDL_WINDOW_HIDDEN;
    }
    SDL_Window* window = SDL_CreateWindow(desc.title.c_str(), desc.size.x, desc.size.y, flags);
    if (window == nullptr) {
        return makeError("SDL_CreateWindow failed", SDL_GetError());
    }
    // The size is given at 100%. Window sizes are in points: pixels on
    // Windows and Linux, so they grow with the display scale; on macOS the
    // pixel density already covers it.
    const float density = SDL_GetWindowPixelDensity(window);
    const float factor = SDL_GetWindowDisplayScale(window) / (density > 0.0f ? density : 1.0f);
    if (factor > 1.0f && !desc.inPixels) {
        SDL_SetWindowSize(window, static_cast<int>(static_cast<float>(desc.size.x) * factor),
                          static_cast<int>(static_cast<float>(desc.size.y) * factor));
        SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
    auto made = std::unique_ptr<Window>(new Window(window));
#if defined(SDL_PLATFORM_MACOS)
    made->m_metalView = SDL_Metal_CreateView(window);
    if (made->m_metalView == nullptr) {
        return makeError("SDL_Metal_CreateView failed", SDL_GetError());
    }
#endif
    return made;
}

Window::~Window() {
    if (m_cursor != nullptr) {
        SDL_SetCursor(SDL_GetDefaultCursor());
        SDL_DestroyCursor(m_cursor);
    }
    if (m_metalView != nullptr) {
        SDL_Metal_DestroyView(m_metalView);
    }
    SDL_DestroyWindow(m_window);
}

void Window::setCursor(const core::Image* picture, IVec2 hot, int scale) {
    SDL_Cursor* made = nullptr;
    if (picture != nullptr && !picture->empty()) {
        scale = std::max(scale, 1);
        const auto size = static_cast<u32>(scale);
        const u32 width = picture->width() * size;
        const u32 height = picture->height() * size;
        std::vector<core::Rgba8> pixels(std::size_t{width} * height);
        for (u32 y = 0; y < height; ++y) {
            for (u32 x = 0; x < width; ++x) {
                pixels[(std::size_t{y} * width) + x] = picture->at(x / size, y / size);
            }
        }
        if (SDL_Surface* surface =
                SDL_CreateSurfaceFrom(static_cast<int>(width), static_cast<int>(height),
                                      SDL_PIXELFORMAT_RGBA32, pixels.data(), static_cast<int>(width * 4));
            surface != nullptr) {
            made = SDL_CreateColorCursor(surface, hot.x * scale, hot.y * scale);
            SDL_DestroySurface(surface);
        }
    }
    SDL_SetCursor(made != nullptr ? made : SDL_GetDefaultCursor());
    if (m_cursor != nullptr) {
        SDL_DestroyCursor(m_cursor);
    }
    m_cursor = made;
}

namespace {

Key translateKey(SDL_Keycode key) {
    switch (key) {
    case SDLK_ESCAPE:
        return Key::Escape;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        return Key::Enter;
    case SDLK_TAB:
        return Key::Tab;
    case SDLK_BACKSPACE:
        return Key::Backspace;
    case SDLK_CAPSLOCK:
        return Key::CapsLock;
    case SDLK_LSHIFT:
        return Key::LeftShift;
    case SDLK_LCTRL:
        return Key::LeftCtrl;
    case SDLK_LALT:
        return Key::LeftAlt;
    case SDLK_RSHIFT:
        return Key::RightShift;
    case SDLK_RCTRL:
        return Key::RightCtrl;
    case SDLK_RALT:
        return Key::RightAlt;
    case SDLK_7:
        return Key::Digit7;
    case SDLK_8:
        return Key::Digit8;
    case SDLK_9:
        return Key::Digit9;
    case SDLK_0:
        return Key::Digit0;
    case SDLK_F1:
        return Key::F1;
    case SDLK_F2:
        return Key::F2;
    case SDLK_F3:
        return Key::F3;
    case SDLK_F4:
        return Key::F4;
    case SDLK_F7:
        return Key::F7;
    case SDLK_F8:
        return Key::F8;
    case SDLK_F10:
        return Key::F10;
    case SDLK_COMMA:
        return Key::Comma;
    case SDLK_PERIOD:
        return Key::Period;
    case SDLK_SLASH:
        return Key::Slash;
    case SDLK_SEMICOLON:
        return Key::Semicolon;
    case SDLK_APOSTROPHE:
        return Key::Apostrophe;
    case SDLK_LEFTBRACKET:
        return Key::LeftBracket;
    case SDLK_RIGHTBRACKET:
        return Key::RightBracket;
    case SDLK_BACKSLASH:
        return Key::Backslash;
    case SDLK_GRAVE:
        return Key::Grave;
    case SDLK_KP_0:
        return Key::Keypad0;
    case SDLK_KP_1:
        return Key::Keypad1;
    case SDLK_KP_2:
        return Key::Keypad2;
    case SDLK_KP_3:
        return Key::Keypad3;
    case SDLK_KP_4:
        return Key::Keypad4;
    case SDLK_KP_5:
        return Key::Keypad5;
    case SDLK_KP_6:
        return Key::Keypad6;
    case SDLK_KP_7:
        return Key::Keypad7;
    case SDLK_KP_8:
        return Key::Keypad8;
    case SDLK_KP_9:
        return Key::Keypad9;
    case SDLK_KP_MULTIPLY:
        return Key::KeypadMultiply;
    case SDLK_KP_DIVIDE:
        return Key::KeypadDivide;
    case SDLK_KP_PERIOD:
        return Key::KeypadPeriod;
    case SDLK_INSERT:
        return Key::Insert;
    case SDLK_5:
        return Key::Digit5;
    case SDLK_6:
        return Key::Digit6;
    case SDLK_MINUS:
        return Key::Minus;
    case SDLK_EQUALS:
        return Key::Equals;
    case SDLK_KP_PLUS:
        return Key::KeypadPlus;
    case SDLK_KP_MINUS:
        return Key::KeypadMinus;
    case SDLK_DELETE:
        return Key::Delete;
    case SDLK_SPACE:
        return Key::Space;
    case SDLK_LEFT:
        return Key::Left;
    case SDLK_RIGHT:
        return Key::Right;
    case SDLK_UP:
        return Key::Up;
    case SDLK_DOWN:
        return Key::Down;
    case SDLK_PAGEUP:
        return Key::PageUp;
    case SDLK_PAGEDOWN:
        return Key::PageDown;
    case SDLK_HOME:
        return Key::Home;
    case SDLK_END:
        return Key::End;
    case SDLK_1:
        return Key::Digit1;
    case SDLK_2:
        return Key::Digit2;
    case SDLK_3:
        return Key::Digit3;
    case SDLK_4:
        return Key::Digit4;
    case SDLK_A:
        return Key::A;
    case SDLK_C:
        return Key::C;
    case SDLK_D:
        return Key::D;
    case SDLK_E:
        return Key::E;
    case SDLK_F:
        return Key::F;
    case SDLK_G:
        return Key::G;
    case SDLK_H:
        return Key::H;
    case SDLK_I:
        return Key::I;
    case SDLK_J:
        return Key::J;
    case SDLK_K:
        return Key::K;
    case SDLK_L:
        return Key::L;
    case SDLK_P:
        return Key::P;
    case SDLK_U:
        return Key::U;
    case SDLK_M:
        return Key::M;
    case SDLK_N:
        return Key::N;
    case SDLK_Q:
        return Key::Q;
    case SDLK_S:
        return Key::S;
    case SDLK_R:
        return Key::R;
    case SDLK_W:
        return Key::W;
    case SDLK_V:
        return Key::V;
    case SDLK_X:
        return Key::X;
    case SDLK_Y:
        return Key::Y;
    case SDLK_Z:
        return Key::Z;
    case SDLK_B:
        return Key::B;
    case SDLK_O:
        return Key::O;
    case SDLK_T:
        return Key::T;
    case SDLK_F5:
        return Key::F5;
    case SDLK_F6:
        return Key::F6;
    case SDLK_F9:
        return Key::F9;
    case SDLK_F11:
        return Key::F11;
    case SDLK_F12:
        return Key::F12;
    default:
        return Key::Unknown;
    }
}

u8 translateModifiers(SDL_Keymod mod) {
    u8 bits = 0;
    if ((mod & SDL_KMOD_SHIFT) != 0) {
        bits |= kModShift;
    }
    if ((mod & SDL_KMOD_CTRL) != 0) {
        bits |= kModCtrl;
    }
    if ((mod & SDL_KMOD_ALT) != 0) {
        bits |= kModAlt;
    }
    if ((mod & SDL_KMOD_GUI) != 0) {
        bits |= kModSuper;
    }
    return bits;
}

std::optional<MouseButton> translateButton(u8 button) {
    switch (button) {
    case SDL_BUTTON_LEFT:
        return MouseButton::Left;
    case SDL_BUTTON_RIGHT:
        return MouseButton::Right;
    case SDL_BUTTON_MIDDLE:
        return MouseButton::Middle;
    default:
        return std::nullopt;
    }
}

// Mouse coordinates come in window points; the renderer works in pixels.
float pixelDensity(SDL_WindowID id) {
    SDL_Window* window = SDL_GetWindowFromID(id);
    const float density = window != nullptr ? SDL_GetWindowPixelDensity(window) : 0.0f;
    return density > 0.0f ? density : 1.0f;
}

std::optional<Event> translate(const SDL_Event& event) {
    switch (event.type) {
    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return Event{.type = Event::Type::Quit};
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        return Event{.type = event.type == SDL_EVENT_KEY_DOWN ? Event::Type::KeyDown : Event::Type::KeyUp,
                     .key = translateKey(event.key.key),
                     .modifiers = translateModifiers(event.key.mod),
                     .repeat = event.key.repeat};
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        return Event{.type = Event::Type::Resized, .size = {event.window.data1, event.window.data2}};
    case SDL_EVENT_MOUSE_MOTION: {
        const float density = pixelDensity(event.motion.windowID);
        return Event{.type = Event::Type::MouseMoved,
                     .position = {event.motion.x * density, event.motion.y * density},
                     .motion = {event.motion.xrel * density, event.motion.yrel * density}};
    }
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP: {
        const auto button = translateButton(event.button.button);
        if (!button) {
            return std::nullopt;
        }
        return Event{.type = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? Event::Type::MouseDown
                                                                       : Event::Type::MouseUp,
                     .modifiers = translateModifiers(SDL_GetModState()),
                     .button = *button};
    }
    case SDL_EVENT_MOUSE_WHEEL: {
        const float sign = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
        return Event{.type = Event::Type::MouseWheel, .wheel = {event.wheel.x * sign, event.wheel.y * sign}};
    }
    case SDL_EVENT_TEXT_INPUT:
        return Event{.type = Event::Type::TextInput, .text = event.text.text};
    default:
        return std::nullopt;
    }
}

} // namespace

// The names of the keys in the settings (mm6.ini).
constexpr std::array<std::pair<std::string_view, Key>, 95> kNames = {{
    {"A", Key::A},
    {"C", Key::C},
    {"D", Key::D},
    {"E", Key::E},
    {"F", Key::F},
    {"G", Key::G},
    {"H", Key::H},
    {"Q", Key::Q},
    {"R", Key::R},
    {"S", Key::S},
    {"V", Key::V},
    {"W", Key::W},
    {"X", Key::X},
    {"Y", Key::Y},
    {"Z", Key::Z},
    {"Tab", Key::Tab},
    {"Enter", Key::Enter},
    {"Escape", Key::Escape},
    {"Space", Key::Space},
    {"Left", Key::Left},
    {"Right", Key::Right},
    {"CapsLock", Key::CapsLock},
    {"Up", Key::Up},
    {"Down", Key::Down},
    {"F5", Key::F5},
    {"F6", Key::F6},
    {"F9", Key::F9},
    {"F11", Key::F11},
    {"F12", Key::F12},
    {"J", Key::J},
    {"M", Key::M},
    {"N", Key::N},
    {"B", Key::B},
    {"O", Key::O},
    {"T", Key::T},
    {"I", Key::I},
    {"K", Key::K},
    {"L", Key::L},
    {"P", Key::P},
    {"U", Key::U},
    {"1", Key::Digit1},
    {"2", Key::Digit2},
    {"3", Key::Digit3},
    {"4", Key::Digit4},
    {"PageUp", Key::PageUp},
    {"PageDown", Key::PageDown},
    {"Home", Key::Home},
    {"End", Key::End},
    {"Delete", Key::Delete},
    {"LeftShift", Key::LeftShift},
    {"LeftCtrl", Key::LeftCtrl},
    {"5", Key::Digit5},
    {"6", Key::Digit6},
    {"Minus", Key::Minus},
    {"Equals", Key::Equals},
    {"KeypadPlus", Key::KeypadPlus},
    {"KeypadMinus", Key::KeypadMinus},
    {"Insert", Key::Insert},
    {"LeftAlt", Key::LeftAlt},
    {"7", Key::Digit7},
    {"8", Key::Digit8},
    {"9", Key::Digit9},
    {"0", Key::Digit0},
    {"F1", Key::F1},
    {"F2", Key::F2},
    {"F3", Key::F3},
    {"F4", Key::F4},
    {"F7", Key::F7},
    {"F8", Key::F8},
    {"F10", Key::F10},
    {"RightShift", Key::RightShift},
    {"RightCtrl", Key::RightCtrl},
    {"RightAlt", Key::RightAlt},
    {"Comma", Key::Comma},
    {"Period", Key::Period},
    {"Slash", Key::Slash},
    {"Semicolon", Key::Semicolon},
    {"Apostrophe", Key::Apostrophe},
    {"LeftBracket", Key::LeftBracket},
    {"RightBracket", Key::RightBracket},
    {"Backslash", Key::Backslash},
    {"Grave", Key::Grave},
    {"Keypad0", Key::Keypad0},
    {"Keypad1", Key::Keypad1},
    {"Keypad2", Key::Keypad2},
    {"Keypad3", Key::Keypad3},
    {"Keypad4", Key::Keypad4},
    {"Keypad5", Key::Keypad5},
    {"Keypad6", Key::Keypad6},
    {"Keypad7", Key::Keypad7},
    {"Keypad8", Key::Keypad8},
    {"Keypad9", Key::Keypad9},
    {"KeypadMultiply", Key::KeypadMultiply},
    {"KeypadDivide", Key::KeypadDivide},
    {"KeypadPeriod", Key::KeypadPeriod},
}};

std::string_view nameOf(Key key) {
    for (const auto& [name, known] : kNames) {
        if (known == key) {
            return name;
        }
    }
    return {};
}

std::optional<Key> keyNamed(std::string_view name) {
    for (const auto& [known, key] : kNames) {
        if (known == name) {
            return key;
        }
    }
    return std::nullopt;
}

std::filesystem::path programDirectory() {
    const char* base = SDL_GetBasePath();
    if (base == nullptr) {
        return {};
    }
    // SDL's path is UTF-8; read as such, not in the system's code page. It
    // ends with a separator, dropped: the folder itself.
    const std::string_view text(base);
    const std::filesystem::path dir{std::u8string(text.begin(), text.end())};
    return dir.has_filename() ? dir : dir.parent_path();
}

std::optional<Event> pollEvent() {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        if (auto translated = translate(event)) {
            return translated;
        }
    }
    return std::nullopt;
}
IVec2 Window::pixelSize() const {
    IVec2 size{};
    SDL_GetWindowSizeInPixels(m_window, &size.x, &size.y);
    return size;
}

float Window::displayScale() const {
    const float scale = SDL_GetWindowDisplayScale(m_window);
    return scale > 0.0f ? scale : 1.0f;
}

void Window::startTextInput() const {
    SDL_StartTextInput(m_window);
}

void Window::setAspectLimits([[maybe_unused]] float minimum, [[maybe_unused]] float maximum) const {
#if !defined(SDL_PLATFORM_MACOS)
    SDL_SetWindowAspectRatio(m_window, minimum, maximum);
#endif
}

void Window::setFullscreen(bool fullscreen) const {
    SDL_SetWindowFullscreen(m_window, fullscreen);
}

void Window::hide() const {
    SDL_HideWindow(m_window);
}

void Window::show() const {
    SDL_ShowWindow(m_window);
}

bool Window::fullscreen() const {
    return (SDL_GetWindowFlags(m_window) & SDL_WINDOW_FULLSCREEN) != 0;
}

bool Window::maximized() const {
    return (SDL_GetWindowFlags(m_window) & SDL_WINDOW_MAXIMIZED) != 0;
}

IVec2 Window::size() const {
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(m_window, &width, &height);
    return {width, height};
}

bool Window::capsLock() {
    return (SDL_GetModState() & SDL_KMOD_CAPS) != 0;
}

void Window::setRelativeMouse(bool relative) const {
    SDL_SetWindowRelativeMouseMode(m_window, relative);
    // Out of it the pointer shows in the middle, where the cross was.
    if (!relative) {
        int width = 0;
        int height = 0;
        SDL_GetWindowSize(m_window, &width, &height);
        SDL_WarpMouseInWindow(m_window, static_cast<float>(width) / 2.0f, static_cast<float>(height) / 2.0f);
    }
}

Result<NativeWindow> Window::nativeWindow() const {
    NativeWindow native;
#if defined(SDL_PLATFORM_WIN32)
    const SDL_PropertiesID props = SDL_GetWindowProperties(m_window);
    native.window = SDL_GetPointerProperty(props, SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);
#elif defined(SDL_PLATFORM_MACOS)
    native.window = SDL_Metal_GetLayer(m_metalView);
#elif defined(SDL_PLATFORM_LINUX)
    const SDL_PropertiesID props = SDL_GetWindowProperties(m_window);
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
