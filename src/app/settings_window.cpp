#include "mm6r/app/settings_window.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <initializer_list>
#include <string_view>
#include <utility>

namespace mm6r::app {

namespace {

constexpr int kWhole = 100;

// Whether two bindings hold the same keys and buttons, in any order.
bool sameBinding(const Binding& a, const Binding& b) {
    const auto has = [](const Binding& binding, const Input& input) {
        return std::ranges::any_of(binding.inputs, [&input](const Input& bound) {
            return bound.key == input.key && bound.button == input.button;
        });
    };
    return a.inputs.size() == b.inputs.size() &&
           std::ranges::all_of(a.inputs, [&](const Input& input) { return has(b, input); });
}

// Binds `command` to `keys` alone, in their order, each taken off the others.
void bindAll(ControlKeys& keys, std::string_view command, std::initializer_list<platform::Key> bound) {
    std::size_t slot = 0;
    for (const auto key : bound) {
        app::bind(keys, command, slot++, Input{.key = key, .button = std::nullopt});
    }
    for (const auto& own : commands()) {
        if (own.name == command) {
            (keys.*(own.binding)).inputs.resize(bound.size());
        }
    }
}

} // namespace

ControlKeys presetKeys(KeyPreset preset) {
    ControlKeys keys;
    if (preset == KeyPreset::Modern) {
        return keys;
    }
    // The original's keys (read from the exe: those it polls, 0x44ca60 and
    // 0x42af10 on; its WM_KEYDOWN's, 0x454949; the hotkeys of the main
    // screen's buttons, 0x41877c to 0x418d23), over mm6r's where the exe has
    // none (the mouse, free look, the saves, the chest, the character
    // window's pages, whose S and A attack here as on the main screen).
    using platform::Key;
    bindAll(keys, "forward", {Key::Up});      // 0x42b001
    bindAll(keys, "back", {Key::Down});       // 0x42b044
    bindAll(keys, "turnLeft", {Key::Left});   // 0x42b087
    bindAll(keys, "turnRight", {Key::Right}); // 0x42b0ee
    bindAll(keys, "strafeLeft", {});          // none of its own
    bindAll(keys, "strafeRight", {});
    bindAll(keys, "strafeHold", {Key::LeftCtrl, Key::RightCtrl}); // 0x42b093, 0x42b0fa
    bindAll(keys, "walk", {});
    bindAll(keys, "runHold", {Key::LeftShift, Key::RightShift});   // 0x42af45
    bindAll(keys, "jump", {Key::X});                               // 0x42b156
    bindAll(keys, "yell", {Key::Y});                               // 0x42b17f
    bindAll(keys, "turnBased", {Key::Enter});                      // 0x42b28c
    bindAll(keys, "castCombat", {Key::S});                         // 0x42b2da
    bindAll(keys, "castAtClick", {Key::LeftCtrl, Key::RightCtrl}); // 0x420b2d
    bindAll(keys, "attack", {Key::A});                             // 0x42f515
    bindAll(keys, "passTurn", {Key::B});                           // 0x42b204
    bindAll(keys, "trigger", {Key::Space});                        // 0x42f55c
    bindAll(keys, "land", {Key::Home});                            // 0x42af72
    bindAll(keys, "flyUp", {Key::PageUp});                         // 0x42af87
    bindAll(keys, "flyDown", {Key::Insert});                       // 0x42af9c
    bindAll(keys, "lookUp", {Key::PageDown});                      // 0x454a16
    bindAll(keys, "lookDown", {Key::Delete});                      // 0x4549f1
    bindAll(keys, "centerView", {Key::End});                       // 0x454a3b
    bindAll(keys, "fullscreen", {Key::F4});                        // 0x4549c4
    bindAll(keys, "questBook", {Key::Q});                          // 0x41890f
    bindAll(keys, "notesBook", {Key::N});                          // 0x41896b
    bindAll(keys, "mapBook", {Key::M});                            // 0x4189c7
    bindAll(keys, "calendarBook", {Key::T});                       // 0x418a23
    bindAll(keys, "spellbook", {Key::C});                          // 0x418c71
    bindAll(keys, "rest", {Key::R});                               // 0x418cca
    bindAll(keys, "reference", {Key::Z});                          // 0x418d23
    return keys;
}

void SettingsModel::open(const Settings& settings) {
    m_opened = settings;
    m_settings = settings;
    m_top = 0;
    m_waiting.reset();
    m_changed = false;
}

bool SettingsModel::takeChanged() noexcept {
    return std::exchange(m_changed, false);
}

void SettingsModel::setTab(SettingsTab tab) noexcept {
    m_tab = tab;
    m_waiting.reset();
}

namespace {

template <typename S>
auto& volumeOf(S& settings, Volume volume) {
    switch (volume) {
    case Volume::Sound:
        return settings.soundVolume;
    case Volume::Voice:
        return settings.voiceVolume;
    case Volume::Music:
        break;
    }
    return settings.musicVolume;
}

} // namespace

int SettingsModel::level(int percent) noexcept {
    return static_cast<int>(std::lround(static_cast<double>(percent) * kLevels / kWhole));
}

int SettingsModel::percentOf(int level) noexcept {
    return static_cast<int>(std::lround(static_cast<double>(level) * kWhole / kLevels));
}

void SettingsModel::stepVolume(Volume volume, int steps) noexcept {
    setVolume(volume, percentOf(std::clamp(level(volumeOf(m_settings, volume)) + steps, 0, kLevels)));
}

void SettingsModel::setVolume(Volume volume, int percent) noexcept {
    volumeOf(m_settings, volume) = std::clamp(percent, 0, kWhole);
    m_changed = true;
}

int SettingsModel::volume(Volume volume) const noexcept {
    return volumeOf(m_settings, volume);
}

int SettingsModel::mouseLevel(int speed) noexcept {
    int nearest = 0;
    for (int level = 1; level <= kLevels; ++level) {
        const auto at = static_cast<std::size_t>(level);
        const auto best = static_cast<std::size_t>(nearest);
        if (std::abs(kMouseSpeeds.at(at) - speed) < std::abs(kMouseSpeeds.at(best) - speed)) {
            nearest = level;
        }
    }
    return nearest;
}

void SettingsModel::stepMouseSpeed(int steps) noexcept {
    setMouseLevel(mouseLevel(m_settings.mouseSpeed) + steps);
}

void SettingsModel::setMouseLevel(int level) noexcept {
    m_settings.mouseSpeed = kMouseSpeeds.at(static_cast<std::size_t>(std::clamp(level, 0, kLevels)));
    m_changed = true;
}

void SettingsModel::toggleInvertMouse() noexcept {
    m_settings.invertMouse = !m_settings.invertMouse;
    m_changed = true;
}

void SettingsModel::toggleWalkSound() noexcept {
    m_settings.walkSound = !m_settings.walkSound;
    m_changed = true;
}

void SettingsModel::toggleBilinearFiltering() noexcept {
    m_settings.bilinearFiltering = !m_settings.bilinearFiltering;
    m_changed = true;
}

void SettingsModel::toggleShowDamage() noexcept {
    m_settings.showDamage = !m_settings.showDamage;
    m_changed = true;
}

void SettingsModel::toggleShowOutline() noexcept {
    m_settings.showOutline = !m_settings.showOutline;
    m_changed = true;
}

void SettingsModel::toggleSkipIntro() noexcept {
    m_settings.skipIntro = !m_settings.skipIntro;
    m_changed = true;
}

void SettingsModel::toggleUseSystemCursor() noexcept {
    m_settings.useSystemCursor = !m_settings.useSystemCursor;
    m_changed = true;
}

void SettingsModel::toggleAlwaysRun() noexcept {
    m_settings.alwaysRun = !m_settings.alwaysRun;
    m_changed = true;
}

void SettingsModel::toggleJumpFlies() noexcept {
    m_settings.jumpFlies = !m_settings.jumpFlies;
    m_changed = true;
}

void SettingsModel::applyPreset(KeyPreset preset) {
    m_settings.keys = presetKeys(preset);
    // Modern runs and flies up by the jump; Classic is the original's.
    m_settings.alwaysRun = preset == KeyPreset::Modern;
    m_settings.jumpFlies = preset == KeyPreset::Modern;
    m_waiting.reset();
    m_changed = true;
}

std::optional<KeyPreset> SettingsModel::preset() const {
    for (const auto preset : {KeyPreset::Modern, KeyPreset::Classic}) {
        const auto keys = presetKeys(preset);
        if (m_settings.alwaysRun == (preset == KeyPreset::Modern) &&
            m_settings.jumpFlies == (preset == KeyPreset::Modern) &&
            std::ranges::all_of(commands(), [&](const Command& command) {
                return sameBinding(keys.*(command.binding), m_settings.keys.*(command.binding));
            })) {
            return preset;
        }
    }
    return std::nullopt;
}

void SettingsModel::scroll(int rows) noexcept {
    const auto last = static_cast<int>(commands().size() - std::min(kRows, commands().size()));
    m_top = static_cast<std::size_t>(std::clamp(static_cast<int>(m_top) + rows, 0, last));
}

void SettingsModel::wait(std::size_t row, std::size_t slot) noexcept {
    const std::size_t command = m_top + row;
    if (row >= kRows || command >= commands().size()) {
        return;
    }
    if (m_waiting && m_waiting->command == command && m_waiting->slot == slot) {
        m_waiting.reset();
        return;
    }
    m_waiting = Waiting{.command = command, .slot = slot};
}

bool SettingsModel::handleWaiting(const platform::Event& event) {
    if (!m_waiting) {
        return false;
    }
    using Type = platform::Event::Type;
    std::optional<Input> input;
    if (event.type == Type::KeyDown && !event.repeat) {
        if (event.key == platform::Key::Escape) {
            // Escape is never bound (it opens the menu): it takes the key off.
            unbind(m_settings.keys, commands()[m_waiting->command].name, m_waiting->slot);
            m_waiting.reset();
            m_changed = true;
            return true;
        }
        if (!platform::nameOf(event.key).empty()) {
            input = Input{.key = event.key, .button = std::nullopt};
        }
    } else if (event.type == Type::MouseDown && event.button != platform::MouseButton::Middle) {
        // Nor the left or the right button (fixedButton): the key is let be.
        m_waiting.reset();
        return true;
    } else if (event.type == Type::MouseDown) {
        input = Input{.key = std::nullopt, .button = event.button};
    }
    if (!input) {
        return false;
    }
    app::bind(m_settings.keys, commands()[m_waiting->command].name, m_waiting->slot, *input);
    m_waiting.reset();
    m_changed = true;
    return true;
}

} // namespace mm6r::app
