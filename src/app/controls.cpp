#include "mm6r/app/controls.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace mm6r::app {

Binding Binding::ofKeys(std::initializer_list<platform::Key> keys) {
    Binding binding;
    for (const auto key : keys) {
        binding.inputs.push_back({.key = key, .button = std::nullopt});
    }
    return binding;
}

Binding Binding::ofButton(platform::MouseButton button) {
    Binding binding;
    binding.inputs.push_back({.key = std::nullopt, .button = button});
    return binding;
}

std::string_view Binding::keyName() const {
    for (const auto& input : inputs) {
        if (input.key) {
            return platform::nameOf(*input.key);
        }
    }
    return {};
}

bool Binding::pressedBy(const platform::Event& event) const {
    bool down = false;
    return changedBy(event, down).has_value() && down;
}

std::optional<std::size_t> Binding::changedBy(const platform::Event& event, bool& down) const {
    using Type = platform::Event::Type;
    const bool isKey = event.type == Type::KeyDown || event.type == Type::KeyUp;
    const bool isButton = event.type == Type::MouseDown || event.type == Type::MouseUp;
    for (std::size_t i = 0; i < inputs.size(); ++i) {
        const auto& input = inputs[i];
        if ((isKey && input.key && event.key == *input.key) ||
            (isButton && input.button && event.button == *input.button)) {
            down = event.type == Type::KeyDown || event.type == Type::MouseDown;
            return i;
        }
    }
    return std::nullopt;
}

namespace {

// The input of a name: a mouse button or a key, Escape not.
std::optional<Input> inputNamed(const nlohmann::json& value) {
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
            return Input{.key = std::nullopt, .button = button};
        }
    }
    if (const auto key = platform::keyNamed(name); key && *key != platform::Key::Escape) {
        return Input{.key = key, .button = std::nullopt};
    }
    return std::nullopt;
}

// The binding of a name, a list of names, or none for null.
std::optional<Binding> bindingNamed(const nlohmann::json& value) {
    Binding binding;
    if (value.is_null()) {
        return binding;
    }
    if (!value.is_array()) {
        const auto input = inputNamed(value);
        if (!input) {
            return std::nullopt;
        }
        binding.inputs.push_back(*input);
        return binding;
    }
    for (const auto& item : value) {
        const auto input = inputNamed(item);
        if (!input) {
            return std::nullopt;
        }
        binding.inputs.push_back(*input);
    }
    return binding;
}

} // namespace

core::Result<ControlKeys> parseControlKeys(std::string_view json, std::string_view source) {
    const auto parsed = nlohmann::json::parse(json, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        return core::makeError("a JSON object is required", std::string(source));
    }
    ControlKeys keys;
    std::vector<std::string_view> names;
    for (const auto& [name, out] : {
             std::pair{"forward", &keys.forward},
             std::pair{"back", &keys.back},
             std::pair{"strafeLeft", &keys.strafeLeft},
             std::pair{"strafeRight", &keys.strafeRight},
             std::pair{"turnLeft", &keys.turnLeft},
             std::pair{"turnRight", &keys.turnRight},
             std::pair{"jump", &keys.jump},
             std::pair{"flyUp", &keys.flyUp},
             std::pair{"flyDown", &keys.flyDown},
             std::pair{"land", &keys.land},
             std::pair{"walk", &keys.walk},
             std::pair{"trigger", &keys.trigger},
             std::pair{"yell", &keys.yell},
             std::pair{"lookUp", &keys.lookUp},
             std::pair{"lookDown", &keys.lookDown},
             std::pair{"centerView", &keys.centerView},
             std::pair{"freeLook", &keys.freeLook},
             std::pair{"action", &keys.action},
             std::pair{"attack", &keys.attack},
             std::pair{"castCombat", &keys.castCombat},
             std::pair{"castNonCombat", &keys.castNonCombat},
             std::pair{"nextCharacter", &keys.nextCharacter},
             std::pair{"statsPage", &keys.statsPage},
             std::pair{"skillsPage", &keys.skillsPage},
             std::pair{"inventoryPage", &keys.inventoryPage},
             std::pair{"awardsPage", &keys.awardsPage},
             std::pair{"questBook", &keys.questBook},
             std::pair{"notesBook", &keys.notesBook},
             std::pair{"mapBook", &keys.mapBook},
             std::pair{"calendarBook", &keys.calendarBook},
             std::pair{"reference", &keys.reference},
             std::pair{"spellbook", &keys.spellbook},
             std::pair{"rest", &keys.rest},
             std::pair{"turnBased", &keys.turnBased},
             std::pair{"passTurn", &keys.passTurn},
             std::pair{"fullscreen", &keys.fullscreen},
             std::pair{"frameRate", &keys.frameRate},
             std::pair{"spot", &keys.spot},
             std::pair{"quickSave", &keys.quickSave},
             std::pair{"quickLoad", &keys.quickLoad},
             std::pair{"takeAll", &keys.takeAll},
             std::pair{"takeGold", &keys.takeGold},
             std::pair{"zoomIn", &keys.zoomIn},
             std::pair{"zoomOut", &keys.zoomOut},
             std::pair{"hireling1", &keys.hireling1},
             std::pair{"hireling2", &keys.hireling2},
             std::pair{"character1", &keys.character1},
             std::pair{"character2", &keys.character2},
             std::pair{"character3", &keys.character3},
             std::pair{"character4", &keys.character4},
         }) {
        names.emplace_back(name);
        const auto it = parsed.find(name);
        if (it == parsed.end()) {
            continue;
        }
        auto binding = bindingNamed(*it);
        if (!binding) {
            return core::makeError(
                "the name of a key (not Escape) or a mouse button, a list of them, or null, is required",
                std::format("{}: {}", source, name));
        }
        *out = std::move(*binding);
    }
    for (const auto& [name, value] : parsed.items()) {
        if (std::ranges::find(names, std::string_view(name)) == names.end()) {
            return core::makeError("no command has that name", std::format("{}: {}", source, name));
        }
    }
    return keys;
}

std::array<const Binding*, Controls::kHeld> Controls::heldBindings() const {
    return {&m_keys.forward,   &m_keys.back, &m_keys.strafeLeft, &m_keys.strafeRight, &m_keys.turnLeft,
            &m_keys.turnRight, &m_keys.jump, &m_keys.flyUp,      &m_keys.flyDown,     &m_keys.land};
}

bool Controls::repeats(const platform::Event& event) const {
    if (event.type != platform::Event::Type::KeyDown || !event.repeat) {
        return true;
    }
    return std::ranges::any_of(std::array{&m_keys.lookUp, &m_keys.lookDown, &m_keys.zoomIn, &m_keys.zoomOut},
                               [&event](const Binding* binding) { return binding->pressedBy(event); });
}

bool Controls::held(Held command) const {
    return std::ranges::any_of(m_held.at(command), [](bool down) { return down; });
}

void Controls::followLock(bool lit) noexcept {
    if (std::ranges::any_of(m_keys.freeLook.inputs,
                            [](const Input& input) { return input.key == platform::Key::CapsLock; })) {
        m_freeLook = lit;
    }
}

void Controls::handle(const platform::Event& event) {
    if (m_keys.freeLook.pressedBy(event)) {
        m_freeLook = !m_freeLook;
    }
    m_action = m_action || m_keys.action.pressedBy(event);
    // Once a press: a key held does not trigger again with its repeats.
    if (m_keys.walk.pressedBy(event) && !event.repeat) {
        m_walking = !m_walking;
    }
    if (m_keys.trigger.pressedBy(event) && !event.repeat) {
        m_trigger = true;
        m_triggerWait = 0.0f;
    }
    if (bool down = false; const auto input = m_keys.trigger.changedBy(event, down)) {
        m_triggerDown.resize(m_keys.trigger.inputs.size());
        m_triggerDown.at(*input) = down;
    }
    m_yell = m_yell || (m_keys.yell.pressedBy(event) && !event.repeat);
    if (m_keys.centerView.pressedBy(event)) {
        m_tilt = {.steps = 0, .level = true};
    }
    m_tilt.steps += (m_keys.lookUp.pressedBy(event) ? 1 : 0) - (m_keys.lookDown.pressedBy(event) ? 1 : 0);
    m_attack = m_attack || (m_keys.attack.pressedBy(event) && !event.repeat);
    m_castCombat = m_castCombat || m_keys.castCombat.pressedBy(event);
    for (const auto& [binding, downs, held] :
         {std::tuple{&m_keys.attack, &m_attackDown, &m_attackHeld},
          std::tuple{&m_keys.castCombat, &m_castCombatDown, &m_castCombatHeld}}) {
        if (bool down = false; const auto input = binding->changedBy(event, down)) {
            downs->resize(binding->inputs.size());
            if (down && !downs->at(*input)) {
                *held = 0.0f;
                if (held == &m_attackHeld) {
                    m_attackWait = 0.0f;
                }
            }
            downs->at(*input) = down;
        }
    }
    m_castNonCombat = m_castNonCombat || m_keys.castNonCombat.pressedBy(event);
    // Each input of a held command is held on its own: letting go of one
    // keeps the command while another is down.
    const auto bindings = heldBindings();
    for (std::size_t command = 0; command < kHeld; ++command) {
        bool down = false;
        if (const auto input = bindings.at(command)->changedBy(event, down)) {
            auto& inputs = m_held.at(command);
            inputs.resize(bindings.at(command)->inputs.size());
            inputs.at(*input) = down;
        }
    }
    if (event.type == platform::Event::Type::MouseMoved && m_freeLook) {
        m_look -= event.motion * kLookSpeed;
    }
}

void Controls::release(const platform::Event& event) {
    using platform::Event;
    if (event.type == Event::Type::KeyUp || event.type == Event::Type::MouseUp) {
        handle(event);
    }
}

game::MotionInput Controls::motion() const {
    const auto axis = [](bool plus, bool minus) { return (plus ? 1.0f : 0.0f) - (minus ? 1.0f : 0.0f); };
    return {.forward = axis(held(Forward), held(Back)),
            .strafe = axis(held(StrafeRight), held(StrafeLeft)),
            .turn = axis(held(TurnLeft), held(TurnRight)),
            .jump = held(Jump),
            .run = !m_walking,
            .rise = axis(held(FlyUp), held(FlyDown)),
            .land = held(Land)};
}

bool Controls::takeAction() {
    return std::exchange(m_action, false);
}

bool Controls::takeTrigger() {
    return std::exchange(m_trigger, false);
}

bool Controls::takeTriggerRepeat(float seconds) {
    if (std::ranges::none_of(m_triggerDown, [](bool down) { return down; })) {
        m_triggerWait = 0.0f;
        return false;
    }
    m_triggerWait += seconds;
    if (m_triggerWait < kTriggerRepeat) {
        return false;
    }
    // One a call: a slow frame does not pile them up.
    m_triggerWait = std::min(m_triggerWait - kTriggerRepeat, kTriggerRepeat);
    return true;
}

bool Controls::takeYell() {
    return std::exchange(m_yell, false);
}

Controls::Tilt Controls::takeTilt() {
    return std::exchange(m_tilt, Tilt{});
}

namespace {

// Whether a key pressed (`pressed`) or held (`downs`) for `held` seconds,
// `seconds` more now, acts: at the press, then held kHoldRepeat on.
bool pressedOrHeld(bool pressed, const std::vector<bool>& downs, float& held, float seconds) {
    if (!std::ranges::any_of(downs, [](bool down) { return down; })) {
        held = 0.0f;
        return pressed;
    }
    held += seconds;
    return pressed || held >= Controls::kHoldRepeat;
}

} // namespace

bool Controls::takeAttack(float seconds, bool evenly) {
    const bool pressed = std::exchange(m_attack, false);
    if (!evenly) {
        return pressedOrHeld(pressed, m_attackDown, m_attackHeld, seconds);
    }
    if (pressed) {
        m_attackWait = 0.0f;
        return true;
    }
    if (std::ranges::none_of(m_attackDown, [](bool down) { return down; })) {
        m_attackWait = 0.0f;
        return false;
    }
    m_attackWait += seconds;
    if (m_attackWait < kEvenRepeat) {
        return false;
    }
    // One a call: a slow frame does not pile them up.
    m_attackWait = std::min(m_attackWait - kEvenRepeat, kEvenRepeat);
    return true;
}

bool Controls::takeCastCombat(float seconds) {
    return pressedOrHeld(std::exchange(m_castCombat, false), m_castCombatDown, m_castCombatHeld, seconds);
}

bool Controls::takeCastNonCombat() {
    return std::exchange(m_castNonCombat, false);
}

Vec2 Controls::takeLook() {
    return std::exchange(m_look, Vec2(0.0f));
}

} // namespace mm6r::app
