#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/game/world.h"
#include "mm6r/platform/window.h"

#include <optional>
#include <string_view>

namespace mm6r::app {

// What a command is bound to: a key, a mouse button, or nothing.
struct Binding {
    std::optional<platform::Key> key;
    std::optional<platform::MouseButton> button;

    [[nodiscard]] static Binding ofKey(platform::Key key) { return {.key = key, .button = std::nullopt}; }
    [[nodiscard]] static Binding ofButton(platform::MouseButton button) {
        return {.key = std::nullopt, .button = button};
    }

    // Whether `event` presses (KeyDown, MouseDown) what this is bound to.
    [[nodiscard]] bool pressedBy(const platform::Event& event) const;
    // Whether `event` presses or lets go of it; `down` is which.
    [[nodiscard]] bool changedBy(const platform::Event& event, bool& down) const;
};

// What the commands one may choose are bound to (ui/controls.json, 08).
struct ControlKeys {
    Binding freeLook = Binding::ofKey(platform::Key::CapsLock);           // free look on and off
    Binding action = Binding::ofButton(platform::MouseButton::Left);      // act on what is pointed at
    Binding castCombat = Binding::ofButton(platform::MouseButton::Right); // cast a combat spell at it
    Binding castNonCombat;                                                // cast a spell not of combat
    Binding turnLeft = Binding::ofKey(platform::Key::Q);
    Binding turnRight = Binding::ofKey(platform::Key::E);
    Binding jump = Binding::ofKey(platform::Key::Space);
    Binding fullscreen = Binding::ofKey(platform::Key::F11); // full screen and back
};

// The bindings of a JSON object of command names (freeLook, action,
// castCombat, castNonCombat, turnLeft, turnRight, jump, fullscreen) to the name of a key
// (platform::keyNamed), of a mouse button (MouseLeft, MouseRight,
// MouseMiddle) or null for none; a command left out keeps its binding.
[[nodiscard]] core::Result<ControlKeys> parseControlKeys(std::string_view json, std::string_view source);

// What the keys and the mouse ask of the party in the game (08-gameplay-
// systems.md; the user's design, the rest of the layout an open question):
// W and S or the up and down arrows walk forward and back, A and D strafe,
// the left and right arrows and the turn keys (Q, E) turn, the jump key
// (Space) jumps. The free look key turns free look on and off (off at the
// start): while it is on the mouse turns the party and tilts the view; while
// it is off the mouse moves the pointer and the view stays. Action (the only
// way to act) and the casts are asked for on what is pointed at, in either
// mode.
class Controls {
public:
    explicit Controls(ControlKeys keys = {}) : m_keys(keys) {}

    // Radians of turn per pixel the mouse moves.
    static constexpr float kLookSpeed = 0.004f;

    void handle(const platform::Event& event);

    // While the party does nothing of itself (in a house): lets go of the
    // keys and buttons let go and follows the pointer, but presses nothing
    // and does not look.
    void release(const platform::Event& event);

    // The motion asked for by the keys held now.
    [[nodiscard]] game::MotionInput motion() const;

    // Whether Action was pressed since the last call (on what is pointed at).
    [[nodiscard]] bool takeAction();
    // Whether a combat cast, or one not of combat, was asked for since the
    // last call (at what is pointed at).
    [[nodiscard]] bool takeCastCombat();
    [[nodiscard]] bool takeCastNonCombat();

    // The turn (x, left positive) and look (y, up positive) the mouse asked
    // for since the last call, in radians.
    [[nodiscard]] Vec2 takeLook();

    // Whether free look is on.
    [[nodiscard]] bool freeLook() const noexcept { return m_freeLook; }

    // What the commands are bound to.
    [[nodiscard]] const ControlKeys& keys() const noexcept { return m_keys; }

private:
    bool m_forward = false;
    bool m_back = false;
    bool m_upArrow = false;
    bool m_downArrow = false;
    bool m_left = false;
    bool m_right = false;
    bool m_turnLeft = false;
    bool m_turnRight = false;
    bool m_jump = false;
    bool m_action = false;
    bool m_castCombat = false;
    bool m_castNonCombat = false;
    bool m_turnLeftKey = false;
    bool m_turnRightKey = false;
    bool m_freeLook = false;
    ControlKeys m_keys;
    Vec2 m_look{0.0f};
};

} // namespace mm6r::app
