#include "mm6r/app/controls.h"

#include <array>
#include <utility>

namespace mm6r::app {

void Controls::handle(const platform::Event& event) {
    using platform::Event;
    using platform::Key;
    switch (event.type) {
    case Event::Type::KeyDown:
    case Event::Type::KeyUp: {
        const bool down = event.type == Event::Type::KeyDown;
        const std::array<std::pair<Key, bool*>, 9> keys{{
            {Key::W, &m_forward},
            {Key::Up, &m_upArrow},
            {Key::S, &m_back},
            {Key::Down, &m_downArrow},
            {Key::A, &m_left},
            {Key::D, &m_right},
            {Key::Left, &m_turnLeft},
            {Key::Right, &m_turnRight},
            {Key::X, &m_jump},
        }};
        for (const auto& [k, held] : keys) {
            if (event.key == k) {
                *held = down;
            }
        }
        if (down && event.key == Key::Space) {
            m_act = true;
        }
        break;
    }
    case Event::Type::MouseDown:
    case Event::Type::MouseUp:
        if (event.button == platform::MouseButton::Right) {
            m_looking = event.type == Event::Type::MouseDown;
        }
        break;
    case Event::Type::MouseMoved:
        if (m_looking && m_hasMouse) {
            m_look -= (event.position - m_mouse) * kLookSpeed;
        }
        m_mouse = event.position;
        m_hasMouse = true;
        break;
    default:
        break;
    }
}

void Controls::release(const platform::Event& event) {
    using platform::Event;
    switch (event.type) {
    case Event::Type::KeyUp:
    case Event::Type::MouseUp:
        handle(event);
        break;
    case Event::Type::MouseMoved:
        m_mouse = event.position;
        m_hasMouse = true;
        break;
    default:
        break;
    }
}

game::MotionInput Controls::motion() const {
    const auto axis = [](bool plus, bool minus) { return (plus ? 1.0f : 0.0f) - (minus ? 1.0f : 0.0f); };
    return {.forward = axis(m_forward || m_upArrow, m_back || m_downArrow),
            .strafe = axis(m_right, m_left),
            .turn = axis(m_turnLeft, m_turnRight),
            .jump = m_jump};
}

bool Controls::takeAct() {
    return std::exchange(m_act, false);
}

Vec2 Controls::takeLook() {
    return std::exchange(m_look, Vec2(0.0f));
}

} // namespace mm6r::app
