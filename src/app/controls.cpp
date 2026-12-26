#include "mm6r/app/controls.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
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

namespace {

constexpr std::array<Command, 53> kCommands{{
    {.name = "forward", .binding = &ControlKeys::forward},
    {.name = "back", .binding = &ControlKeys::back},
    {.name = "strafeLeft", .binding = &ControlKeys::strafeLeft},
    {.name = "strafeRight", .binding = &ControlKeys::strafeRight},
    {.name = "turnLeft", .binding = &ControlKeys::turnLeft},
    {.name = "turnRight", .binding = &ControlKeys::turnRight},
    {.name = "jump", .binding = &ControlKeys::jump},
    {.name = "flyUp", .binding = &ControlKeys::flyUp},
    {.name = "flyDown", .binding = &ControlKeys::flyDown},
    {.name = "land", .binding = &ControlKeys::land},
    {.name = "walk", .binding = &ControlKeys::walk},
    {.name = "strafeHold", .binding = &ControlKeys::strafeHold},
    {.name = "runHold", .binding = &ControlKeys::runHold},
    {.name = "freeLook", .binding = &ControlKeys::freeLook},
    {.name = "trigger", .binding = &ControlKeys::trigger},
    {.name = "yell", .binding = &ControlKeys::yell},
    {.name = "lookUp", .binding = &ControlKeys::lookUp},
    {.name = "lookDown", .binding = &ControlKeys::lookDown},
    {.name = "centerView", .binding = &ControlKeys::centerView},
    {.name = "attack", .binding = &ControlKeys::attack},
    {.name = "castCombat", .binding = &ControlKeys::castCombat},
    {.name = "castNonCombat", .binding = &ControlKeys::castNonCombat},
    {.name = "castAtClick", .binding = &ControlKeys::castAtClick},
    {.name = "nextCharacter", .binding = &ControlKeys::nextCharacter},
    {.name = "statsPage", .binding = &ControlKeys::statsPage},
    {.name = "modifiersPage", .binding = &ControlKeys::modifiersPage},
    {.name = "skillsPage", .binding = &ControlKeys::skillsPage},
    {.name = "inventoryPage", .binding = &ControlKeys::inventoryPage},
    {.name = "awardsPage", .binding = &ControlKeys::awardsPage},
    {.name = "questBook", .binding = &ControlKeys::questBook},
    {.name = "notesBook", .binding = &ControlKeys::notesBook},
    {.name = "mapBook", .binding = &ControlKeys::mapBook},
    {.name = "calendarBook", .binding = &ControlKeys::calendarBook},
    {.name = "reference", .binding = &ControlKeys::reference},
    {.name = "spellbook", .binding = &ControlKeys::spellbook},
    {.name = "rest", .binding = &ControlKeys::rest},
    {.name = "turnBased", .binding = &ControlKeys::turnBased},
    {.name = "passTurn", .binding = &ControlKeys::passTurn},
    {.name = "fullscreen", .binding = &ControlKeys::fullscreen},
    {.name = "frameRate", .binding = &ControlKeys::frameRate},
    {.name = "spot", .binding = &ControlKeys::spot},
    {.name = "quickSave", .binding = &ControlKeys::quickSave},
    {.name = "quickLoad", .binding = &ControlKeys::quickLoad},
    {.name = "takeAll", .binding = &ControlKeys::takeAll},
    {.name = "takeGold", .binding = &ControlKeys::takeGold},
    {.name = "zoomIn", .binding = &ControlKeys::zoomIn},
    {.name = "zoomOut", .binding = &ControlKeys::zoomOut},
    {.name = "hireling1", .binding = &ControlKeys::hireling1},
    {.name = "hireling2", .binding = &ControlKeys::hireling2},
    {.name = "character1", .binding = &ControlKeys::character1},
    {.name = "character2", .binding = &ControlKeys::character2},
    {.name = "character3", .binding = &ControlKeys::character3},
    {.name = "character4", .binding = &ControlKeys::character4},
}};

bool sameInput(const Input& a, const Input& b) {
    return a.key == b.key && a.button == b.button;
}

const Command* commandNamed(std::string_view name) {
    for (const auto& command : kCommands) {
        if (command.name == name) {
            return &command;
        }
    }
    return nullptr;
}

} // namespace

std::span<const Command> commands() noexcept {
    return kCommands;
}

bool mayShareKeys(std::string_view a, std::string_view b) noexcept {
    const auto ofChest = [](std::string_view name) { return name == "takeAll" || name == "takeGold"; };
    const auto modifiers = [](std::string_view x, std::string_view y) {
        return x == "strafeHold" && y == "castAtClick";
    };
    return ofChest(a) != ofChest(b) || modifiers(a, b) || modifiers(b, a);
}

std::string_view inputName(const Input& input) {
    if (input.key) {
        return platform::nameOf(*input.key);
    }
    if (input.button) {
        switch (*input.button) {
        case platform::MouseButton::Left:
            return "MouseLeft";
        case platform::MouseButton::Right:
            return "MouseRight";
        case platform::MouseButton::Middle:
            return "MouseMiddle";
        }
    }
    return {};
}

std::string bindingText(const Binding& binding) {
    std::string out;
    for (const auto& input : binding.inputs) {
        if (!out.empty()) {
            out += ", ";
        }
        out += inputName(input);
    }
    return out;
}

bool fixedButton(const Input& input) noexcept {
    return !input.key &&
           (input.button == platform::MouseButton::Left || input.button == platform::MouseButton::Right);
}

void keepMouseButtons(ControlKeys& keys) {
    for (const auto& command : kCommands) {
        std::erase_if((keys.*(command.binding)).inputs,
                      [](const Input& input) { return fixedButton(input); });
    }
    keys.action = Binding::ofButton(platform::MouseButton::Left);
}

void bind(ControlKeys& keys, std::string_view command, std::size_t slot, const Input& input) {
    const auto* own = commandNamed(command);
    if (own == nullptr || input.key == platform::Key::Escape || (!input.key && !input.button) ||
        fixedButton(input)) {
        return;
    }
    for (const auto& other : kCommands) {
        if (other.name == command || !mayShareKeys(other.name, command)) {
            std::erase_if((keys.*(other.binding)).inputs,
                          [&input](const Input& bound) { return sameInput(bound, input); });
        }
    }
    auto& inputs = (keys.*(own->binding)).inputs;
    if (slot < inputs.size()) {
        inputs.at(slot) = input;
    } else {
        inputs.push_back(input);
    }
}

void unbind(ControlKeys& keys, std::string_view command, std::size_t slot) {
    if (const auto* own = commandNamed(command)) {
        auto& inputs = (keys.*(own->binding)).inputs;
        if (slot < inputs.size()) {
            inputs.erase(inputs.begin() + static_cast<std::ptrdiff_t>(slot));
        }
    }
}

core::Result<ControlKeys> parseControlKeys(std::string_view json, std::string_view source) {
    const auto parsed = nlohmann::json::parse(json, nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        return core::makeError("a JSON object is required", std::string(source));
    }
    ControlKeys keys;
    std::vector<std::string_view> names;
    for (const auto& [name, member] : kCommands) {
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
        keys.*member = std::move(*binding);
    }
    for (const auto& [name, value] : parsed.items()) {
        // Action, a command of an earlier beta's settings, the left button's now.
        if (name != "action" && std::ranges::find(names, std::string_view(name)) == names.end()) {
            return core::makeError("no command has that name", std::format("{}: {}", source, name));
        }
    }
    keepMouseButtons(keys);
    return keys;
}

std::array<const Binding*, Controls::kHeld> Controls::heldBindings() const {
    return {&m_keys.forward,    &m_keys.back,    &m_keys.strafeLeft, &m_keys.strafeRight, &m_keys.turnLeft,
            &m_keys.turnRight,  &m_keys.jump,    &m_keys.flyUp,      &m_keys.flyDown,     &m_keys.land,
            &m_keys.strafeHold, &m_keys.runHold, &m_keys.castAtClick};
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
         {std::tuple{&m_keys.attack, &m_attackDown, &m_attackWait},
          std::tuple{&m_keys.castCombat, &m_castCombatDown, &m_castCombatHeld}}) {
        if (bool down = false; const auto input = binding->changedBy(event, down)) {
            downs->resize(binding->inputs.size());
            if (down && !downs->at(*input)) {
                *held = 0.0f;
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
        const Vec2 motion(event.motion.x, m_inverted ? -event.motion.y : event.motion.y);
        m_look -= motion * (kLookSpeed * m_lookSpeed);
    }
}

void Controls::setKeys(ControlKeys keys) {
    m_keys = std::move(keys);
    for (auto& inputs : m_held) {
        inputs.clear();
    }
    m_triggerDown.clear();
    m_attackDown.clear();
    m_castCombatDown.clear();
}

void Controls::setLook(float speed, bool inverted) noexcept {
    m_lookSpeed = speed;
    m_inverted = inverted;
}

Controls::CharacterStep Controls::characterStep(const platform::Event& event) {
    if (m_keys.nextCharacter.pressedBy(event)) {
        return {.by = 1, .round = true};
    }
    if (event.type != platform::Event::Type::MouseWheel || event.wheel.x == 0.0f) {
        return {};
    }
    m_wheelAcross += event.wheel.x;
    if (std::abs(m_wheelAcross) < 1.0f) {
        return {};
    }
    // The system's x is the other way round from the way the wheel turns
    // (seen by the user).
    const int by = m_wheelAcross < 0.0f ? 1 : -1;
    m_wheelAcross = 0.0f;
    return {.by = by, .round = false};
}

void Controls::release(const platform::Event& event) {
    using platform::Event;
    if (event.type == Event::Type::KeyUp || event.type == Event::Type::MouseUp) {
        handle(event);
    }
}

game::MotionInput Controls::motion() const {
    const auto axis = [](bool plus, bool minus) { return (plus ? 1.0f : 0.0f) - (minus ? 1.0f : 0.0f); };
    // The strafe held: the turning keys step aside, no faster than one way.
    const bool aside = held(StrafeHold);
    const float turn = axis(held(TurnLeft), held(TurnRight));
    return {.forward = axis(held(Forward), held(Back)),
            .strafe =
                std::clamp(axis(held(StrafeRight), held(StrafeLeft)) - (aside ? turn : 0.0f), -1.0f, 1.0f),
            .turn = aside ? 0.0f : turn,
            .jump = held(Jump),
            .run = (m_alwaysRun != m_walking) != held(RunHold),
            .rise = axis(held(FlyUp), held(FlyDown)),
            .land = held(Land),
            .jumpFlies = m_jumpFlies};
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

bool Controls::takeAttack(float seconds) {
    if (std::exchange(m_attack, false)) {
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
