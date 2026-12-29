#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

struct SDL_Window;
struct SDL_Cursor;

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

// Keys the application and the debug UI react to; others are Unknown.
enum class Key {
    Unknown,
    Escape,
    Enter,
    Tab,
    Backspace,
    Delete,
    CapsLock,
    Space,
    Left,
    Right,
    Up,
    Down,
    PageUp,
    PageDown,
    Home,
    End,
    A,
    B,
    C,
    D,
    E,
    F,
    G,
    H,
    I,
    J,
    K,
    L,
    M,
    N,
    O,
    P,
    Q,
    R,
    S,
    T,
    U,
    V,
    W,
    X,
    Y,
    Z,
    F5,
    F6,
    F9,
    F11,
    F12,
    Digit1,
    Digit2,
    Digit3,
    Digit4,
    LeftShift,
    LeftCtrl,
    Digit5,
    Digit6,
    Minus,
    Equals,
    KeypadPlus,
    KeypadMinus,
    Insert,
    LeftAlt,
    // Any other key the player may bind in the settings window.
    Digit7,
    Digit8,
    Digit9,
    Digit0,
    F1,
    F2,
    F3,
    F4,
    F7,
    F8,
    F10,
    RightShift,
    RightCtrl,
    RightAlt,
    Comma,
    Period,
    Slash,
    Semicolon,
    Apostrophe,
    LeftBracket,
    RightBracket,
    Backslash,
    Grave,
    Keypad0,
    Keypad1,
    Keypad2,
    Keypad3,
    Keypad4,
    Keypad5,
    Keypad6,
    Keypad7,
    Keypad8,
    Keypad9,
    KeypadMultiply,
    KeypadDivide,
    KeypadPeriod,
};

// Modifier keys held during a key event (bit set).
enum Modifier : u8 {
    kModShift = 1 << 0,
    kModCtrl = 1 << 1,
    kModAlt = 1 << 2,
    kModSuper = 1 << 3,
};

enum class MouseButton { Left, Right, Middle };

struct Event {
    enum class Type { Quit, KeyDown, KeyUp, Resized, MouseMoved, MouseDown, MouseUp, MouseWheel, TextInput };

    Type type = Type::Quit;
    Key key = Key::Unknown;                 // KeyDown, KeyUp
    u8 modifiers = 0;                       // KeyDown, KeyUp, MouseDown, MouseUp: Modifier bits
    bool repeat = false;                    // KeyDown: a repeat of a key held
    IVec2 size{};                           // Resized: new size in pixels
    Vec2 position{};                        // MouseMoved: cursor position in pixels
    Vec2 motion{};                          // MouseMoved: how far it moved, in pixels (also
                                            // while the mouse is relative and the cursor hidden)
    MouseButton button = MouseButton::Left; // MouseDown, MouseUp
    Vec2 wheel{};                           // MouseWheel: x right, y away from the user
    std::string text{};                     // TextInput: UTF-8
};

// The key of a name in key settings and --press: a letter ("F"), a digit
// ("7"), F1 to F12, Tab, Enter, Escape, Space, CapsLock, the arrows, the
// left and right Shift, Ctrl and Alt, the signs (Comma, Period, Slash,
// Semicolon, Apostrophe, LeftBracket, RightBracket, Backslash, Grave, Minus,
// Equals) and the keypad's (Keypad0 to Keypad9, KeypadPlus, KeypadMinus,
// KeypadMultiply, KeypadDivide, KeypadPeriod); nullopt for any other.
[[nodiscard]] std::optional<Key> keyNamed(std::string_view name);
// The name of `key` as keyNamed reads it; empty for a key without one.
[[nodiscard]] std::string_view nameOf(Key key);

// Next pending event of the application, if any. Never blocks. Requires a
// live Platform.
std::optional<Event> pollEvent();

// The directory of the program (requires a live Platform); empty if unknown.
[[nodiscard]] std::filesystem::path programDirectory();

// Native handles the renderer needs to create its swap chain.
struct NativeWindow {
    enum class Kind { Default, Wayland };

    void* window = nullptr;  // HWND, CAMetalLayer*, X11 window id or wl_surface*
    void* display = nullptr; // X11 Display* or wl_display*; null elsewhere
    Kind kind = Kind::Default;
};

struct WindowDesc {
    std::string title;
    IVec2 size{1280, 720}; // at 100% display scale; scaled to the monitor's DPI
    bool inPixels = false; // `size` in the screen's pixels, not scaled
    // Made full screen or maximized at once, so that nothing is laid out for
    // a window it is not (`size` stays its size as a window).
    bool fullscreen = false;
    bool maximized = false;
    // Off the screen until `show`: the game makes its graphics first, for
    // with Vulkan the driver takes a full screen window off the screen while
    // it makes its device, and the desktop showed for a moment.
    bool hidden = false;
};

class Window {
public:
    static core::Result<std::unique_ptr<Window>> create(const WindowDesc& desc);
    ~Window();

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    [[nodiscard]] IVec2 pixelSize() const;

    // Content scale of the monitor the window is on (1 at 96 DPI, 2 at 200%):
    // how much UI sizes given in pixels at 100% should grow.
    [[nodiscard]] float displayScale() const;
    [[nodiscard]] core::Result<NativeWindow> nativeWindow() const;

    // Starts delivering TextInput events for this window.
    void startTextInput() const;

    // Whether the lamp of Caps Lock is lit.
    [[nodiscard]] static bool capsLock();

    // The mouse relative (free look): the cursor hidden and kept in the
    // window, MouseMoved giving only how far it moved; or back to normal.
    void setRelativeMouse(bool relative) const;

    // The mouse pointer: `picture` (opaque where it is drawn) grown `scale`
    // times, clicking at `hot` of it; nullptr, the system's own.
    void setCursor(const core::Image* picture, IVec2 hot, int scale);

    // Full screen (borderless, the monitor's own resolution) or back to the
    // window as it was.
    void setFullscreen(bool fullscreen) const;

    // Takes it off the screen (the game closing).
    void hide() const;

    // Puts a window made hidden on the screen.
    void show() const;

    // Whether it is full screen or maximized now, and its size as `create`
    // takes it with `inPixels` (unscaled).
    [[nodiscard]] bool fullscreen() const;
    [[nodiscard]] bool maximized() const;
    [[nodiscard]] IVec2 size() const;

    // Keeps the proportions of the window, width to height, within
    // [minimum, maximum] while the player resizes it. Not on macOS: for a
    // range SDL gives the window the proportions 0 to 0 there, and the
    // program ends as it comes back from full screen.
    void setAspectLimits(float minimum, float maximum) const;

private:
    explicit Window(SDL_Window* window) : m_window(window) {}

    SDL_Window* m_window = nullptr;
    SDL_Cursor* m_cursor = nullptr; // the one set by setCursor, if any
    // macOS: the view with the layer Metal draws into. Made here, on the main
    // thread: given the window alone, bgfx asks that thread for a layer from
    // its own while it waits for bgfx, and neither goes on.
    void* m_metalView = nullptr;
};

} // namespace mm6r::platform
