#include "mm6r/app/controls.h"

#include <nlohmann/json.hpp>

#include <array>
#include <format>
#include <string>
#include <utility>

namespace mm6r::app {

bool Binding::pressedBy(const platform::Event& event) const {
    bool down = false;
    return changedBy(event, down) && down;
}

bool Binding::changedBy(const platform::Event& event, bool& down) const {
    using Type = platform::Event::Type;
    if ((event.type == Type::KeyDown || event.type == Type::KeyUp) && key && event.key == *key) {
        down = event.type == Type::KeyDown;
        return true;
    }
    if ((event.type == Type::MouseDown || event.type == Type::MouseUp) && button && event.button == *button) {
        down = event.type == Type::MouseDown;
        return true;
    }
    return false;
}

namespace {

// The binding of a name: a key, a mouse button, or none for null.
std::optional<Binding> bindingNamed(const nlohmann::json& value) {
    if (value.is_null()) {
        return Binding{};
    }
    if (!value.is_string()) {
        return std::nullopt;
    }
    const auto name = value.get<std::string>();
    constexpr std::array<std::pair<std::string_view, platform::MouseButton>, 3> kButtons{{
        {"MouseLeft", platform::MouseButton::Left},
        {"MouseRight", platform::MouseButton::Right},
        {"MouseMiddle", platform::MouseButton::Middle},
    }};
    for (const auto& [known, button] : kButtons) {
        if (known == name) {
            return Binding::ofButton(button);
        }
    }
    if (const auto key = platform::keyNamed(name)) {
        return Binding::ofKey(*key);
    }
    return std::nullopt;
}

} // namespace

core::Result<ControlKeys> parseControlKeys(std::string_view json, std::string_view source) {
    const auto parsed = nlohmann::json::parse(json, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        return core::makeError("a JSON object is required", std::string(source));
    }
    ControlKeys keys;
    for (const auto& [name, out] :
         {std::pair{"freeLook", &keys.freeLook}, std::pair{"action", &keys.action},
          std::pair{"castCombat", &keys.castCombat}, std::pair{"castNonCombat", &keys.castNonCombat},
          std::pair{"turnLeft", &keys.turnLeft}, std::pair{"turnRight", &keys.turnRight}}) {
        const auto it = parsed.find(name);
        if (it == parsed.end()) {
            continue;
        }
        const auto binding = bindingNamed(*it);
        if (!binding) {
            return core::makeError("the name of a key or a mouse button, or null, is required",
                                   std::format("{}: {}", source, name));
        }
        *out = *binding;
    }
    return keys;
}

void Controls::handle(const platform::Event& event) {
    using platform::Event;
    using platform::Key;
    // The commands one may bind, to keys or mouse buttons.
    if (m_keys.freeLook.pressedBy(event)) {
        m_freeLook = !m_freeLook;
    }
    m_action = m_action || m_keys.action.pressedBy(event);
    m_castCombat = m_castCombat || m_keys.castCombat.pressedBy(event);
    m_castNonCombat = m_castNonCombat || m_keys.castNonCombat.pressedBy(event);
    for (const auto& [binding, held] :
         {std::pair{&m_keys.turnLeft, &m_turnLeftKey}, std::pair{&m_keys.turnRight, &m_turnRightKey}}) {
        bool down = false;
        if (binding->changedBy(event, down)) {
            *held = down;
        }
    }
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
            .turn = axis(m_turnLeft || m_turnLeftKey, m_turnRight || m_turnRightKey),
            .jump = m_jump};
}

bool Controls::takeAct() {
    return std::exchange(m_act, false);
}

bool Controls::takeAction() {
    return std::exchange(m_action, false);
}

bool Controls::takeCastCombat() {
    return std::exchange(m_castCombat, false);
}

bool Controls::takeCastNonCombat() {
    return std::exchange(m_castNonCombat, false);
}

Vec2 Controls::takeLook() {
    return std::exchange(m_look, Vec2(0.0f));
}

} // namespace mm6r::app
