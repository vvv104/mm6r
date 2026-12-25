#include "mm6r/render/imgui_input.h"

#include <imgui.h>

namespace mm6r::render {

using platform::Event;
using platform::Key;
using platform::MouseButton;

namespace {

ImGuiKey imguiKey(Key key) {
    switch (key) {
    case Key::Escape:
        return ImGuiKey_Escape;
    case Key::Enter:
        return ImGuiKey_Enter;
    case Key::Tab:
        return ImGuiKey_Tab;
    case Key::Backspace:
        return ImGuiKey_Backspace;
    case Key::Delete:
        return ImGuiKey_Delete;
    case Key::CapsLock:
        return ImGuiKey_CapsLock;
    case Key::F11:
        return ImGuiKey_F11;
    case Key::Space:
        return ImGuiKey_Space;
    case Key::Left:
        return ImGuiKey_LeftArrow;
    case Key::Right:
        return ImGuiKey_RightArrow;
    case Key::Up:
        return ImGuiKey_UpArrow;
    case Key::Down:
        return ImGuiKey_DownArrow;
    case Key::PageUp:
        return ImGuiKey_PageUp;
    case Key::Insert:
        return ImGuiKey_Insert;
    case Key::LeftAlt:
        return ImGuiKey_LeftAlt;
    case Key::PageDown:
        return ImGuiKey_PageDown;
    case Key::Home:
        return ImGuiKey_Home;
    case Key::End:
        return ImGuiKey_End;
    case Key::A:
        return ImGuiKey_A;
    case Key::C:
        return ImGuiKey_C;
    case Key::D:
        return ImGuiKey_D;
    case Key::E:
        return ImGuiKey_E;
    case Key::F:
        return ImGuiKey_F;
    case Key::G:
        return ImGuiKey_G;
    case Key::H:
        return ImGuiKey_H;
    case Key::J:
        return ImGuiKey_J;
    case Key::M:
        return ImGuiKey_M;
    case Key::N:
        return ImGuiKey_N;
    case Key::Q:
        return ImGuiKey_Q;
    case Key::R:
        return ImGuiKey_R;
    case Key::S:
        return ImGuiKey_S;
    case Key::W:
        return ImGuiKey_W;
    case Key::V:
        return ImGuiKey_V;
    case Key::X:
        return ImGuiKey_X;
    case Key::Y:
        return ImGuiKey_Y;
    case Key::Z:
        return ImGuiKey_Z;
    case Key::B:
        return ImGuiKey_B;
    case Key::I:
        return ImGuiKey_I;
    case Key::K:
        return ImGuiKey_K;
    case Key::L:
        return ImGuiKey_L;
    case Key::O:
        return ImGuiKey_O;
    case Key::P:
        return ImGuiKey_P;
    case Key::T:
        return ImGuiKey_T;
    case Key::U:
        return ImGuiKey_U;
    case Key::F5:
        return ImGuiKey_F5;
    case Key::F6:
        return ImGuiKey_F6;
    case Key::F9:
        return ImGuiKey_F9;
    case Key::F12:
        return ImGuiKey_F12;
    case Key::Digit1:
        return ImGuiKey_1;
    case Key::Digit2:
        return ImGuiKey_2;
    case Key::Digit3:
        return ImGuiKey_3;
    case Key::Digit4:
        return ImGuiKey_4;
    case Key::Digit5:
        return ImGuiKey_5;
    case Key::Digit6:
        return ImGuiKey_6;
    case Key::LeftShift:
        return ImGuiKey_LeftShift;
    case Key::LeftCtrl:
        return ImGuiKey_LeftCtrl;
    case Key::Minus:
        return ImGuiKey_Minus;
    case Key::Equals:
        return ImGuiKey_Equal;
    case Key::KeypadPlus:
        return ImGuiKey_KeypadAdd;
    case Key::KeypadMinus:
        return ImGuiKey_KeypadSubtract;
    case Key::Digit7:
        return ImGuiKey_7;
    case Key::Digit8:
        return ImGuiKey_8;
    case Key::Digit9:
        return ImGuiKey_9;
    case Key::Digit0:
        return ImGuiKey_0;
    case Key::F1:
        return ImGuiKey_F1;
    case Key::F2:
        return ImGuiKey_F2;
    case Key::F3:
        return ImGuiKey_F3;
    case Key::F4:
        return ImGuiKey_F4;
    case Key::F7:
        return ImGuiKey_F7;
    case Key::F8:
        return ImGuiKey_F8;
    case Key::F10:
        return ImGuiKey_F10;
    case Key::RightShift:
        return ImGuiKey_RightShift;
    case Key::RightCtrl:
        return ImGuiKey_RightCtrl;
    case Key::RightAlt:
        return ImGuiKey_RightAlt;
    case Key::Comma:
        return ImGuiKey_Comma;
    case Key::Period:
        return ImGuiKey_Period;
    case Key::Slash:
        return ImGuiKey_Slash;
    case Key::Semicolon:
        return ImGuiKey_Semicolon;
    case Key::Apostrophe:
        return ImGuiKey_Apostrophe;
    case Key::LeftBracket:
        return ImGuiKey_LeftBracket;
    case Key::RightBracket:
        return ImGuiKey_RightBracket;
    case Key::Backslash:
        return ImGuiKey_Backslash;
    case Key::Grave:
        return ImGuiKey_GraveAccent;
    case Key::Keypad0:
        return ImGuiKey_Keypad0;
    case Key::Keypad1:
        return ImGuiKey_Keypad1;
    case Key::Keypad2:
        return ImGuiKey_Keypad2;
    case Key::Keypad3:
        return ImGuiKey_Keypad3;
    case Key::Keypad4:
        return ImGuiKey_Keypad4;
    case Key::Keypad5:
        return ImGuiKey_Keypad5;
    case Key::Keypad6:
        return ImGuiKey_Keypad6;
    case Key::Keypad7:
        return ImGuiKey_Keypad7;
    case Key::Keypad8:
        return ImGuiKey_Keypad8;
    case Key::Keypad9:
        return ImGuiKey_Keypad9;
    case Key::KeypadMultiply:
        return ImGuiKey_KeypadMultiply;
    case Key::KeypadDivide:
        return ImGuiKey_KeypadDivide;
    case Key::KeypadPeriod:
        return ImGuiKey_KeypadDecimal;
    case Key::Unknown:
        break;
    }
    return ImGuiKey_None;
}

int imguiButton(MouseButton button) {
    switch (button) {
    case MouseButton::Left:
        return ImGuiMouseButton_Left;
    case MouseButton::Right:
        return ImGuiMouseButton_Right;
    case MouseButton::Middle:
        return ImGuiMouseButton_Middle;
    }
    return ImGuiMouseButton_Left;
}

void feedKey(ImGuiIO& io, const Event& event) {
    const bool down = event.type == Event::Type::KeyDown;
    io.AddKeyEvent(ImGuiMod_Ctrl, (event.modifiers & platform::kModCtrl) != 0);
    io.AddKeyEvent(ImGuiMod_Shift, (event.modifiers & platform::kModShift) != 0);
    io.AddKeyEvent(ImGuiMod_Alt, (event.modifiers & platform::kModAlt) != 0);
    io.AddKeyEvent(ImGuiMod_Super, (event.modifiers & platform::kModSuper) != 0);
    const ImGuiKey key = imguiKey(event.key);
    if (key != ImGuiKey_None) {
        io.AddKeyEvent(key, down);
    }
}

} // namespace

void feedImGuiInput(ImGuiIO& io, const Event& event) {
    switch (event.type) {
    case Event::Type::MouseMoved:
        io.AddMousePosEvent(event.position.x, event.position.y);
        break;
    case Event::Type::MouseDown:
    case Event::Type::MouseUp:
        io.AddMouseButtonEvent(imguiButton(event.button), event.type == Event::Type::MouseDown);
        break;
    case Event::Type::MouseWheel:
        io.AddMouseWheelEvent(event.wheel.x, event.wheel.y);
        break;
    case Event::Type::KeyDown:
    case Event::Type::KeyUp:
        feedKey(io, event);
        break;
    case Event::Type::TextInput:
        io.AddInputCharactersUTF8(event.text.c_str());
        break;
    default:
        break;
    }
}

} // namespace mm6r::render
