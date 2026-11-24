#include "mm6r/app/controls.h"

#include <nlohmann/json.hpp>

#include <array>
#include <format>
#include <string>
#include <utility>

namespace mm6r::app {

core::Result<ControlKeys> parseControlKeys(std::string_view json, std::string_view source) {
    const auto parsed = nlohmann::json::parse(json, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        return core::makeError("a JSON object is required", std::string(source));
    }
    ControlKeys keys;
    for (const auto& [name, out] : {std::pair{"freeLook", &keys.freeLook}}) {
        const auto it = parsed.find(name);
        if (it == parsed.end()) {
            continue;
        }
        const auto key = it->is_string() ? platform::keyNamed(it->get<std::string>()) : std::nullopt;
        if (!key) {
            return core::makeError("the name of a key is required", std::format("{}: {}", source, name));
        }
        *out = *key;
    }
    return keys;
}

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
        if (down && event.key == m_keys.freeLook) {
            m_freeLook = !m_freeLook;
        }
        break;
    }
    case Event::Type::MouseMoved:
        if (m_freeLook) {
            m_look -= event.motion * kLookSpeed;
        }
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
