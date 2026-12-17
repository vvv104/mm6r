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
