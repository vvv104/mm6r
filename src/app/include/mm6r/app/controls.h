#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/game/world.h"
#include "mm6r/platform/window.h"

#include <array>
#include <cstddef>
#include <initializer_list>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::app {

// One key or one mouse button.
struct Input {
    std::optional<platform::Key> key;
    std::optional<platform::MouseButton> button;
};

// What a command is bound to: any of a list of keys and mouse buttons, or
// nothing.
struct Binding {
    std::vector<Input> inputs;

    [[nodiscard]] static Binding ofKeys(std::initializer_list<platform::Key> keys);
    [[nodiscard]] static Binding ofKey(platform::Key key) { return ofKeys({key}); }
    [[nodiscard]] static Binding ofButton(platform::MouseButton button);

    // The name of its first key (platform::nameOf), for hints; empty without one.
    [[nodiscard]] std::string_view keyName() const;
    // Whether `event` presses (KeyDown, MouseDown) one of the inputs.
    [[nodiscard]] bool pressedBy(const platform::Event& event) const;
    // Which input `event` presses or lets go of, if any; `down` is which.
    [[nodiscard]] std::optional<std::size_t> changedBy(const platform::Event& event, bool& down) const;
};

// What the commands are bound to (the [mm6r] section of mm6.ini, 08): every key but
// Escape, which opens the game's menu and closes what is open, may be chosen.
struct ControlKeys {
    // Held: the party walks, strafes, turns and jumps while one is down.
    Binding forward = Binding::ofKeys({platform::Key::W, platform::Key::Up});
    Binding back = Binding::ofKeys({platform::Key::S, platform::Key::Down});
    Binding strafeLeft = Binding::ofKey(platform::Key::A);
    Binding strafeRight = Binding::ofKey(platform::Key::D);
    Binding turnLeft = Binding::ofKeys({platform::Key::Q, platform::Key::Left});
    Binding turnRight = Binding::ofKeys({platform::Key::E, platform::Key::Right});
    Binding jump = Binding::ofKey(platform::Key::LeftShift);
    // Flight (Fly on): up, down, and down to the ground at once (the exe's
    // PageUp, Insert and Home); the left Alt down too, beside the walking
    // keys as the jump (the user's design). The jump pressed again in the
    // air rises too.
    Binding flyUp = Binding::ofKey(platform::Key::PageUp);
    Binding flyDown = Binding::ofKeys({platform::Key::Insert, platform::Key::LeftAlt});
    Binding land = Binding::ofKey(platform::Key::Home);
    // Pressed: walking rather than running, and back (the user's design; the
    // exe walks or runs while Shift is held).
    Binding walk = Binding::ofKey(platform::Key::LeftCtrl);
    // Held: the turning keys step aside instead (the exe's Ctrl with the
    // arrows, 0x42b093; none here, the classic keys' Ctrl); walking rather
    // than running, or running rather than walking, while it is down (the
    // exe's Shift, 0x42af45; the classic keys').
    Binding strafeHold;
    Binding runHold;
    // Pressed.
    Binding freeLook = Binding::ofKey(platform::Key::CapsLock); // free look on and off
    // Act on what is pointed at: the left button, always, no command of the
    // settings (keepMouseButtons; the user's rule).
    Binding action = Binding::ofButton(platform::MouseButton::Left);
    Binding trigger = Binding::ofKey(platform::Key::Space); // act as Action does, once a press
    Binding yell = Binding::ofKey(platform::Key::Y);        // the selected character yells (the exe's)
    // The view up, down and level (the exe's), each press and each repeat of a key held.
    Binding lookUp = Binding::ofKey(platform::Key::PageDown);
    Binding lookDown = Binding::ofKey(platform::Key::Delete);
    Binding centerView = Binding::ofKey(platform::Key::End);
    // Strike at the monster pointed at, else at the nearest seen (the exe's
    // A, which strafes here).
    Binding attack = Binding::ofKey(platform::Key::F);
    // Cast the quick spell, aimed as the attack (the exe's S, the quick spell key,
    // which walks here; the right button shows what is under it).
    Binding castCombat = Binding::ofKey(platform::Key::C);
    Binding castNonCombat; // cast a spell not of combat
    // Held: a click on a monster casts the quick spell at it instead (the
    // exe's Ctrl with the click, 0x420b2d, the classic keys'; the right Ctrl
    // here, the left one walking).
    Binding castAtClick = Binding::ofKey(platform::Key::RightCtrl);
    Binding turnBased = Binding::ofKey(platform::Key::Enter);   // the turn-based mode on and off (the exe's)
    Binding passTurn = Binding::ofKey(platform::Key::X);        // let the turn go (the exe's B)
    Binding nextCharacter = Binding::ofKey(platform::Key::Tab); // select the next who can act
    // The character window's pages: each opens the window at its page, or
    // turns the open window to it. P (profile) and V (victories) for Stats
    // and Awards, since S and A, the exe's, walk.
    Binding statsPage = Binding::ofKey(platform::Key::P);
    Binding modifiersPage = Binding::ofKey(platform::Key::O); // ours: the page of modifiers
    Binding skillsPage = Binding::ofKey(platform::Key::K);
    Binding inventoryPage = Binding::ofKey(platform::Key::I);
    Binding awardsPage = Binding::ofKey(platform::Key::V);
    Binding questBook = Binding::ofKey(platform::Key::J);    // the book of quests, open and shut
    Binding notesBook = Binding::ofKey(platform::Key::N);    // the book of notes, open and shut
    Binding mapBook = Binding::ofKey(platform::Key::M);      // the book of the map, open and shut
    Binding calendarBook = Binding::ofKey(platform::Key::T); // the book of time, open and shut
    Binding reference = Binding::ofKey(platform::Key::Z);    // the quick reference (to come)
    Binding spellbook = Binding::ofKey(platform::Key::B);    // the spellbook
    Binding rest = Binding::ofKey(platform::Key::R);         // wait a day (until the rest window)
    Binding fullscreen = Binding::ofKey(platform::Key::F11); // full screen and back
    Binding frameRate = Binding::ofKey(platform::Key::F12);  // the frame rate in the corner, on and off
    Binding spot = Binding::ofKey(platform::Key::F6);        // note where the party is (checks)
    Binding quickSave = Binding::ofKey(platform::Key::F5);   // save into the last save made
    Binding quickLoad = Binding::ofKey(platform::Key::F9);   // load the last save made
    Binding takeAll = Binding::ofKey(platform::Key::Space);  // an open chest: take all and close it
    Binding takeGold = Binding::ofKey(platform::Key::G);     // an open chest: take its gold and close it
    // The minimap nearer and farther (the exe's + or = and -).
    Binding zoomIn = Binding::ofKeys({platform::Key::Equals, platform::Key::KeypadPlus});
    Binding zoomOut = Binding::ofKeys({platform::Key::Minus, platform::Key::KeypadMinus});
    // Talk to the first and the second hireling (the exe's).
    Binding hireling1 = Binding::ofKey(platform::Key::Digit5);
    Binding hireling2 = Binding::ofKey(platform::Key::Digit6);
    // The first to fourth character, as a click on their face (the exe's):
    // the item in the hand into their bag, else they are selected, and the
    // one selected opens their window.
    Binding character1 = Binding::ofKey(platform::Key::Digit1);
    Binding character2 = Binding::ofKey(platform::Key::Digit2);
    Binding character3 = Binding::ofKey(platform::Key::Digit3);
    Binding character4 = Binding::ofKey(platform::Key::Digit4);
};

// A command of ControlKeys: its name (as parseControlKeys reads it) and its
// binding.
struct Command {
    std::string_view name;
    Binding ControlKeys::* binding;
};

// Every command, in the order of the settings (ui/mm6r.ini).
[[nodiscard]] std::span<const Command> commands() noexcept;

// Whether the commands `a` and `b` may have a key in common: those of an open
// chest (takeAll, takeGold) with those of the world, never two of either;
// and the strafe held with the cast at a click, the one acting with the
// turning keys, the other with the click (the exe's Ctrl, both).
[[nodiscard]] bool mayShareKeys(std::string_view a, std::string_view b) noexcept;

// The name of an input as the settings write it: the key's (platform::nameOf),
// MouseLeft, MouseRight, MouseMiddle.
[[nodiscard]] std::string_view inputName(const Input& input);
// The names of a binding's inputs with commas between them ("W, Up"); empty
// for none.
[[nodiscard]] std::string bindingText(const Binding& binding);

// Whether `input` is the left or the right mouse button: never bound by
// the settings, as Escape and the wheel are not (the user's rule: they
// click the windows and the world as they do in either set of keys; the
// right tells what a thing is). The left is Action's alone, always.
[[nodiscard]] bool fixedButton(const Input& input) noexcept;
// Takes the left and the right buttons off every command, and Action to the
// left alone.
void keepMouseButtons(ControlKeys& keys);

// Puts `input` as the key `slot` (0 the first, 1 the second) of `command`
// (the settings window's two columns; one with no first key gets it as its
// first), taking it off any other command that may not share it (one key,
// one action, the user's rule) and off the command's other slot. Escape
// and the left and the right buttons are never bound; an unknown command
// (Action too) does nothing.
void bind(ControlKeys& keys, std::string_view command, std::size_t slot, const Input& input);
// Takes the key `slot` off `command`; its second becomes its first.
void unbind(ControlKeys& keys, std::string_view command, std::size_t slot);

// The bindings of a JSON object of command names (the fields of
// ControlKeys) to the name of a key (platform::keyNamed) or of a mouse
// button (MouseLeft, MouseRight, MouseMiddle), a list of them, or null for
// none; a command left out keeps its binding. Escape is not bound; a name
// that is no command's is an error, but Action, an earlier beta's, passed
// over; the left and the right buttons are passed over (keepMouseButtons).
[[nodiscard]] core::Result<ControlKeys> parseControlKeys(std::string_view json, std::string_view source);

// What the keys and the mouse ask of the party in the game (08-gameplay-
// systems.md; the user's design): the held commands walk, strafe, turn,
// jump and fly. The free look key turns free look on and off (off at the start):
// while it is on the mouse turns the party and tilts the view; while it is
// off the mouse moves the pointer and the view stays. Action (the only way
// to act) and the casts are asked for on what is pointed at, in either mode.
class Controls {
public:
    explicit Controls(ControlKeys keys = {}) : m_keys(std::move(keys)) {}

    // Whether `event` is to be acted on as a key held repeats it: a press,
    // a key let go or anything not a key is; of the system's repeats only
    // those of the tilt and the zoom, which step on while held (the user's
    // rule: every other command acts once a press, however long it is held;
    // the motion, the attack and the casts go on by the keys held, not by
    // their repeats).
    [[nodiscard]] bool repeats(const platform::Event& event) const;

    // Radians of turn per pixel the mouse moves.
    static constexpr float kLookSpeed = 0.004f;

    void handle(const platform::Event& event);

    // While the party does nothing of itself (in a house): lets go of the
    // keys and buttons let go, but presses nothing and does not look.
    void release(const platform::Event& event);

    // The characters to step by an event: `by` 1 to the right, -1 to the
    // left, 0 none; `round` whether past the last it goes round to the first.
    struct CharacterStep {
        int by = 0;
        bool round = true;
    };
    // By Next character one to the right, round; by the wheel across one
    // each whole notch it turned, the way it turned, not round (bound to
    // nothing, as the left and the right buttons; the user's design).
    [[nodiscard]] CharacterStep characterStep(const platform::Event& event);

    // The motion asked for by the keys held now.
    [[nodiscard]] game::MotionInput motion() const;

    // Whether Action was pressed since the last call (on what is pointed at).
    [[nodiscard]] bool takeAction();
    // Whether the trigger was pressed since the last call; and, its key held
    // `seconds` more, whether it repeats now: every kTriggerRepeat seconds
    // from the press, to pick up what lies near one by one (the user's design).
    [[nodiscard]] bool takeTrigger();
    [[nodiscard]] bool takeTriggerRepeat(float seconds);
    static constexpr float kTriggerRepeat = 0.1f;
    // How long the attack's or the combat cast's key is held before it goes
    // on (the system's usual wait before a key repeats).
    static constexpr float kHoldRepeat = 0.5f;
    // The steps of the view up (positive) and down asked for since the last
    // call, and whether it was asked to level since; the steps after it count.
    struct Tilt {
        int steps = 0;
        bool level = false;
    };
    [[nodiscard]] Tilt takeTilt();
    // Whether the yell was pressed since the last call.
    [[nodiscard]] bool takeYell();
    // With `seconds` more, whether the attack was pressed since the last
    // call, or its key held repeats now: every kEvenRepeat seconds from the
    // press, the first wait as the rest, so a press is one attack and held
    // the characters strike one after another at an even pace; held, it
    // goes on whatever other key is pressed, a key of motion too (the
    // user's design; the system's repeats stop at another key, and they are
    // no presses here).
    [[nodiscard]] bool takeAttack(float seconds);
    static constexpr float kEvenRepeat = 0.1f;
    // Whether a combat cast, or one not of combat, was asked for since the
    // last call (at what is pointed at); the combat cast's key held asks on,
    // as the attack's.
    [[nodiscard]] bool takeCastCombat(float seconds);
    [[nodiscard]] bool takeCastNonCombat();
    // Whether the cast-at-click key is down now.
    [[nodiscard]] bool castAtClickHeld() const { return held(CastAtClick); }

    // The turn (x, left positive) and look (y, up positive) the mouse asked
    // for since the last call, in radians.
    [[nodiscard]] Vec2 takeLook();

    // Whether free look is on.
    [[nodiscard]] bool freeLook() const noexcept { return m_freeLook; }
    // Turns free look on or off.
    void setFreeLook(bool on) noexcept { m_freeLook = on; }
    // While its key is Caps Lock, free look is on as the lamp of Caps Lock
    // is lit (`lit`), so the two never part, a save loaded or the window
    // left (the user's rule); with another key the lamp says nothing.
    void followLock(bool lit) noexcept;

    // What the commands are bound to.
    [[nodiscard]] const ControlKeys& keys() const noexcept { return m_keys; }
    // Binds the commands anew (the settings window): every key and button
    // is taken as let go; free look stays as it is.
    void setKeys(ControlKeys keys);
    // How fast the mouse turns and tilts in free look, the turn of kLookSpeed
    // by `speed` (the settings' percent over 100), and whether moving it
    // forward looks down (`inverted`).
    void setLook(float speed, bool inverted) noexcept;
    // Whether the party runs unless told to walk (the settings' AlwaysRun,
    // the user's design; the exe walks unless Shift is held), the walk key's
    // switch and the run held each the other way.
    void setAlwaysRun(bool always) noexcept { m_alwaysRun = always; }
    // Whether the jump pressed again in the air with Fly flies up (the
    // settings' JumpFlies, the user's design; the exe's does nothing there).
    void setJumpFlies(bool flies) noexcept { m_jumpFlies = flies; }

private:
    // The held commands, in this order.
    enum Held : std::size_t {
        Forward,
        Back,
        StrafeLeft,
        StrafeRight,
        TurnLeft,
        TurnRight,
        Jump,
        FlyUp,
        FlyDown,
        Land,
        StrafeHold,
        RunHold,
        CastAtClick,
        kHeld
    };
    [[nodiscard]] std::array<const Binding*, kHeld> heldBindings() const;
    [[nodiscard]] bool held(Held command) const;

    std::array<std::vector<bool>, kHeld> m_held; // by command, by input
    bool m_walking = false;                      // the walk key pressed an odd number of times
    bool m_action = false;
    bool m_trigger = false;
    std::vector<bool> m_triggerDown; // by input of the trigger
    float m_triggerWait = 0.0f;      // held since the press or the last repeat
    bool m_yell = false;
    Tilt m_tilt;
    bool m_attack = false;
    bool m_castCombat = false;
    std::vector<bool> m_attackDown;     // by input of the attack
    std::vector<bool> m_castCombatDown; // by input of the combat cast
    float m_castCombatHeld = 0.0f;      // so the combat cast's
    float m_attackWait = 0.0f;          // the attack's key held since its press or the last repeat
    bool m_castNonCombat = false;
    bool m_freeLook = false;
    ControlKeys m_keys;
    float m_wheelAcross = 0.0f; // of a notch, turned and not stepped yet
    Vec2 m_look{0.0f};
    float m_lookSpeed = 1.0f;
    bool m_inverted = false;
    bool m_alwaysRun = true;
    bool m_jumpFlies = true;
};

} // namespace mm6r::app
