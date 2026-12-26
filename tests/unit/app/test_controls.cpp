#include "mm6r/app/controls.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <ostream>

using mm6r::app::Controls;
using mm6r::platform::Event;
using mm6r::platform::Key;
using mm6r::platform::MouseButton;

namespace {

Event key(Key k, bool down) {
    return {.type = down ? Event::Type::KeyDown : Event::Type::KeyUp, .key = k};
}

Event mouse(float dx, float dy) {
    return {.type = Event::Type::MouseMoved, .motion = {dx, dy}};
}

Event button(MouseButton b, bool down) {
    return {.type = down ? Event::Type::MouseDown : Event::Type::MouseUp, .button = b};
}

} // namespace

TEST_CASE("Controls turn held keys into the party's motion") {
    Controls controls;
    CHECK(controls.motion().forward == doctest::Approx(0.0f));
    controls.handle(key(Key::W, true));
    controls.handle(key(Key::A, true));
    controls.handle(key(Key::Right, true));
    controls.handle(key(Key::LeftShift, true));
    auto motion = controls.motion();
    CHECK(motion.forward == doctest::Approx(1.0f));
    CHECK(motion.strafe == doctest::Approx(-1.0f));
    CHECK(motion.turn == doctest::Approx(-1.0f));
    CHECK(motion.jump);
    controls.handle(key(Key::Down, true)); // back cancels forward
    controls.handle(key(Key::W, false));
    controls.handle(key(Key::LeftShift, false));
    motion = controls.motion();
    CHECK(motion.forward == doctest::Approx(-1.0f));
    CHECK_FALSE(motion.jump);
}

TEST_CASE("Controls let go, without walking or looking, while the party is busy") {
    Controls controls;
    controls.handle(key(Key::CapsLock, true)); // free look on
    controls.handle(key(Key::W, true));
    // In a house: what is pressed or moved there does nothing, what is let
    // go is let go.
    controls.release(key(Key::A, true));
    controls.release(key(Key::W, false));
    controls.release(mouse(200.0f, -50.0f));
    controls.release(key(Key::CapsLock, true));
    CHECK(controls.motion().forward == doctest::Approx(0.0f));
    CHECK(controls.motion().strafe == doctest::Approx(0.0f));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
    CHECK(controls.freeLook()); // kept as it was
    // Back outside the mouse looks again.
    controls.handle(mouse(10.0f, 0.0f));
    CHECK(controls.takeLook().x == doctest::Approx(-10.0f * Controls::kLookSpeed));
}

TEST_CASE("Controls: Space triggers, the left Shift jumps, the left Ctrl turns walking on and off; X does "
          "nothing") {
    Controls controls;
    controls.handle(key(Key::Space, true));
    CHECK_FALSE(controls.motion().jump);
    CHECK_FALSE(controls.takeAction());
    CHECK(controls.takeTrigger());
    CHECK_FALSE(controls.takeTrigger()); // once a press
    Event held = key(Key::Space, true);
    held.repeat = true;
    controls.handle(held);
    CHECK_FALSE(controls.takeTrigger()); // a key held does not trigger again
    // Held, it repeats ten times a second from the press, whatever the
    // system's repeat (the user's design); let go, it stops.
    CHECK_FALSE(controls.takeTriggerRepeat(0.05f));
    CHECK(controls.takeTriggerRepeat(0.06f));
    CHECK_FALSE(controls.takeTriggerRepeat(0.05f));
    CHECK(controls.takeTriggerRepeat(0.05f));
    CHECK_FALSE(controls.takeTriggerRepeat(1.0f / 30.0f));
    controls.handle(key(Key::Space, false));
    CHECK_FALSE(controls.takeTriggerRepeat(1.0f));
    controls.handle(key(Key::Space, true));
    CHECK(controls.takeTrigger());
    CHECK_FALSE(controls.takeTriggerRepeat(0.09f)); // counted from the new press
    controls.handle(key(Key::Space, false));
    controls.handle(key(Key::LeftShift, true));
    CHECK(controls.motion().jump);
    controls.handle(key(Key::LeftShift, false));
    CHECK(controls.motion().run);
    // The left Ctrl turns walking on and off.
    controls.handle(key(Key::LeftCtrl, true));
    controls.handle(key(Key::LeftCtrl, false));
    CHECK_FALSE(controls.motion().run);
    Event repeated = key(Key::LeftCtrl, true);
    repeated.repeat = true;
    controls.handle(repeated); // a key held does not turn it back
    CHECK_FALSE(controls.motion().run);
    controls.handle(key(Key::LeftCtrl, true));
    CHECK(controls.motion().run);
    controls.handle(key(Key::X, true));
    CHECK_FALSE(controls.motion().jump);
}

TEST_CASE("Controls: Page Down, Delete and End tilt the view up, down and level, as the exe") {
    Controls controls;
    controls.handle(key(Key::PageDown, true));
    controls.handle(key(Key::PageDown, true)); // a key held repeats
    controls.handle(key(Key::Delete, true));
    auto tilt = controls.takeTilt();
    CHECK(tilt.steps == 1);
    CHECK_FALSE(tilt.level);
    controls.handle(key(Key::Delete, true));
    controls.handle(key(Key::End, true));
    controls.handle(key(Key::PageDown, true));
    tilt = controls.takeTilt();
    CHECK(tilt.level);
    CHECK(tilt.steps == 1); // only what came after the level
    CHECK(controls.takeTilt().steps == 0);
}

TEST_CASE("Controls: a key held acts once, but the tilt's and the zoom's, whose repeats step on") {
    const Controls controls;
    const auto repeat = [](Key k) {
        Event event = key(k, true);
        event.repeat = true;
        return event;
    };
    for (const Key k :
         {Key::PageDown, Key::Delete, Key::Equals, Key::KeypadPlus, Key::Minus, Key::KeypadMinus}) {
        CHECK(controls.repeats(repeat(k)));
    }
    // The toggles, the windows, the books, the characters, the turns, the
    // rest, Escape: once a press.
    for (const Key k : {Key::Enter, Key::CapsLock, Key::F11, Key::J, Key::M, Key::P, Key::Digit1, Key::Tab,
                        Key::X, Key::R, Key::End, Key::Escape, Key::F6, Key::G}) {
        CHECK_FALSE(controls.repeats(repeat(k)));
    }
    // A press itself, a key let go, a click: not repeats at all.
    CHECK(controls.repeats(key(Key::Enter, true)));
    CHECK(controls.repeats(key(Key::Enter, false)));
    CHECK(controls.repeats(button(MouseButton::Left, true)));
}

TEST_CASE("Controls look with the mouse only while free look is on") {
    Controls controls;
    CHECK_FALSE(controls.freeLook());
    controls.handle(mouse(50.0f, 0.0f));
    controls.handle(button(MouseButton::Right, true)); // no longer looks
    controls.handle(mouse(50.0f, 0.0f));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
    controls.handle(key(Key::CapsLock, true));
    controls.handle(key(Key::CapsLock, false));
    CHECK(controls.freeLook());
    controls.handle(mouse(-10.0f, -10.0f)); // left and up
    const auto look = controls.takeLook();
    CHECK(look.x == doctest::Approx(10.0f * Controls::kLookSpeed));
    CHECK(look.y == doctest::Approx(10.0f * Controls::kLookSpeed));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
    controls.handle(key(Key::CapsLock, true)); // off again
    CHECK_FALSE(controls.freeLook());
    controls.handle(mouse(30.0f, 0.0f));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
    controls.setFreeLook(true); // as the game asks
    CHECK(controls.freeLook());
    controls.setFreeLook(false);
    CHECK_FALSE(controls.freeLook());
}

TEST_CASE("Controls: free look is on while the Caps Lock lamp is, as its key is Caps Lock") {
    Controls controls;
    controls.followLock(true); // the lamp lit as the game starts or a save is loaded
    CHECK(controls.freeLook());
    controls.followLock(false);
    CHECK_FALSE(controls.freeLook());
    // Another key chosen, the lamp says nothing.
    mm6r::app::ControlKeys keys;
    keys.freeLook = mm6r::app::Binding::ofKey(Key::G);
    Controls other(keys);
    other.followLock(true);
    CHECK_FALSE(other.freeLook());
    other.handle(key(Key::G, true));
    other.followLock(false);
    CHECK(other.freeLook());
}

TEST_CASE("Controls: the free look key is the one chosen") {
    mm6r::app::ControlKeys keys;
    keys.freeLook = mm6r::app::Binding::ofKey(Key::G);
    Controls controls(keys);
    controls.handle(key(Key::CapsLock, true));
    CHECK_FALSE(controls.freeLook());
    controls.handle(key(Key::G, true));
    CHECK(controls.freeLook());
}

TEST_CASE("Controls: Q and E turn, in either mode") {
    Controls controls;
    controls.handle(key(Key::Q, true));
    CHECK(controls.motion().turn == doctest::Approx(1.0f));
    controls.handle(key(Key::Q, false));
    controls.handle(key(Key::E, true));
    CHECK(controls.motion().turn == doctest::Approx(-1.0f));
    controls.handle(key(Key::E, false));
    CHECK(controls.motion().turn == doctest::Approx(0.0f));
}

TEST_CASE("Controls: the left button acts once a press; the right casts nothing") {
    Controls controls;
    controls.handle(button(MouseButton::Left, true));
    controls.handle(button(MouseButton::Left, false));
    CHECK(controls.takeAction());
    CHECK_FALSE(controls.takeAction());
    controls.handle(button(MouseButton::Right, true));
    CHECK_FALSE(controls.takeCastCombat(0.0f)); // the right button shows what is under it
    CHECK_FALSE(controls.takeCastNonCombat());  // bound to nothing at first
    mm6r::app::ControlKeys keys;
    keys.castNonCombat = mm6r::app::Binding::ofButton(MouseButton::Middle);
    Controls bound(keys);
    bound.handle(button(MouseButton::Middle, true));
    CHECK(bound.takeCastNonCombat());
}

TEST_CASE("Controls: the combat cast key goes on while held, after a wait, another key pressed too") {
    constexpr float kFrame = 1.0f / 60.0f;
    Controls controls;
    controls.handle(key(Key::C, true));
    CHECK(controls.takeCastCombat(kFrame));
    // A press is one cast: held, it waits before it goes on.
    for (float held = kFrame; held + kFrame < Controls::kHoldRepeat; held += kFrame) {
        CHECK_FALSE(controls.takeCastCombat(kFrame));
    }
    CHECK(controls.takeCastCombat(Controls::kHoldRepeat));
    CHECK(controls.takeCastCombat(kFrame)); // held on
    controls.handle(key(Key::D, true));     // strafing on: the system's repeats of C stop, the cast does not
    CHECK(controls.takeCastCombat(kFrame));
    controls.handle(key(Key::C, false));
    CHECK_FALSE(controls.takeCastCombat(Controls::kHoldRepeat));
    // A press let go before it was taken still counts once.
    controls.handle(key(Key::C, true));
    controls.handle(key(Key::C, false));
    CHECK(controls.takeCastCombat(kFrame));
    CHECK_FALSE(controls.takeCastCombat(Controls::kHoldRepeat));
}

TEST_CASE("Controls: the attack key held goes on at an even pace, the first wait as the rest, another key "
          "pressed too") {
    constexpr float kFrame = 1.0f / 64.0f;
    Controls controls;
    controls.handle(key(Key::F, true));
    CHECK(controls.takeAttack(kFrame));
    controls.handle(key(Key::W, true)); // walking on: the system's repeats of F stop, the attack does not
    int attacks = 0;
    for (int frame = 0; frame < 75; ++frame) {
        attacks += controls.takeAttack(kFrame) ? 1 : 0;
    }
    CHECK(attacks == 11); // 75 frames held, some 1.17 s: every kEvenRepeat
    // The system's repeats of the key are no presses of their own.
    Event repeat = key(Key::F, true);
    repeat.repeat = true;
    controls.handle(repeat);
    CHECK_FALSE(controls.takeAttack(kFrame));
    // Let go, it stops; a press let go before it was taken still counts once.
    controls.handle(key(Key::F, false));
    CHECK_FALSE(controls.takeAttack(Controls::kEvenRepeat));
    controls.handle(key(Key::F, true));
    controls.handle(key(Key::F, false));
    CHECK(controls.takeAttack(kFrame));
    CHECK_FALSE(controls.takeAttack(Controls::kEvenRepeat));
    // Pressed anew, it waits anew.
    controls.handle(key(Key::F, true));
    CHECK(controls.takeAttack(kFrame));
    CHECK_FALSE(controls.takeAttack(Controls::kEvenRepeat - kFrame));
    CHECK(controls.takeAttack(2.0f * kFrame));
}

TEST_CASE("Controls: a held command lasts while any of its keys is down") {
    Controls controls;
    controls.handle(key(Key::W, true));
    controls.handle(key(Key::Up, true));
    controls.handle(key(Key::W, false));
    CHECK(controls.motion().forward == doctest::Approx(1.0f)); // Up still down
    controls.handle(key(Key::Up, false));
    CHECK(controls.motion().forward == doctest::Approx(0.0f));
}

TEST_CASE("Controls: the characters step by Tab, and by the wheel across a whole notch each way") {
    mm6r::app::Controls controls;
    using mm6r::platform::Event;
    const auto across = [](float x) { return Event{.type = Event::Type::MouseWheel, .wheel = {x, 0.0f}}; };
    const auto tab = controls.characterStep(key(Key::Tab, true));
    CHECK(tab.by == 1);
    CHECK(tab.round);
    // The system's x is the other way round from the wheel's turn.
    const auto right = controls.characterStep(across(-1.0f));
    CHECK(right.by == 1);
    CHECK_FALSE(right.round);
    CHECK(controls.characterStep(across(1.0f)).by == -1);
    CHECK(controls.characterStep(Event{.type = Event::Type::MouseWheel, .wheel = {0.0f, 1.0f}}).by == 0);
    // A fine wheel's parts make a notch.
    CHECK(controls.characterStep(across(-0.4f)).by == 0);
    CHECK(controls.characterStep(across(-0.4f)).by == 0);
    CHECK(controls.characterStep(across(-0.4f)).by == 1);
}

TEST_CASE("commands: the left and the right buttons are never bound, the left Action's always") {
    const auto keys = mm6r::app::parseControlKeys(
        R"({"attack": ["MouseLeft", "F"], "yell": "MouseRight", "action": "E"})", "controls.json");
    REQUIRE(keys);
    auto k = keys.value();
    CHECK(mm6r::app::bindingText(k.attack) == "F");
    CHECK(k.yell.inputs.empty());
    CHECK(mm6r::app::bindingText(k.action) == "MouseLeft");
    // Bound in the window: neither button takes a slot; Action is no command to bind.
    const mm6r::app::Input left{.key = std::nullopt, .button = MouseButton::Left};
    const mm6r::app::Input right{.key = std::nullopt, .button = MouseButton::Right};
    mm6r::app::bind(k, "attack", 0, left);
    mm6r::app::bind(k, "attack", 1, right);
    CHECK(mm6r::app::bindingText(k.attack) == "F");
    mm6r::app::bind(k, "action", 0, mm6r::app::Input{.key = Key::G, .button = std::nullopt});
    mm6r::app::unbind(k, "action", 0);
    CHECK(mm6r::app::bindingText(k.action) == "MouseLeft");
    CHECK(std::ranges::none_of(mm6r::app::commands(), [](const auto& c) { return c.name == "action"; }));
    // The middle button may be bound.
    mm6r::app::bind(k, "attack", 1, mm6r::app::Input{.key = std::nullopt, .button = MouseButton::Middle});
    CHECK(mm6r::app::bindingText(k.attack) == "F, MouseMiddle");
}

TEST_CASE("Controls: the keys of the commands from JSON") {
    const auto keys = mm6r::app::parseControlKeys(
        R"({"freeLook": "Tab", "action": "Space", "castNonCombat": "MouseMiddle", "castCombat": null})",
        "controls.json");
    REQUIRE(keys);
    CHECK(keys.value().freeLook.pressedBy(key(Key::Tab, true)));
    // Action, an earlier beta's, is passed over: the left button's alone.
    CHECK_FALSE(keys.value().action.pressedBy(key(Key::Space, true)));
    CHECK(keys.value().action.pressedBy(button(MouseButton::Left, true)));
    CHECK(keys.value().castNonCombat.pressedBy(button(MouseButton::Middle, true)));
    CHECK(keys.value().castCombat.inputs.empty());
    const auto kept = mm6r::app::parseControlKeys("{}", "controls.json");
    REQUIRE(kept);
    const auto& k = kept.value();
    CHECK(k.freeLook.pressedBy(key(Key::CapsLock, true)));
    CHECK(k.action.pressedBy(button(MouseButton::Left, true)));
    CHECK(k.castCombat.pressedBy(key(Key::C, true)));
    CHECK(k.character1.pressedBy(key(Key::Digit1, true)));
    CHECK(k.takeAll.pressedBy(key(Key::Space, true)));
    CHECK(k.character4.pressedBy(key(Key::Digit4, true)));
    CHECK(k.turnLeft.pressedBy(key(Key::Q, true)));
    CHECK(k.turnLeft.pressedBy(key(Key::Left, true)));
    CHECK(k.forward.pressedBy(key(Key::W, true)));
    CHECK(k.forward.pressedBy(key(Key::Up, true)));
    CHECK(k.fullscreen.pressedBy(key(Key::F11, true)));
    CHECK(k.spot.pressedBy(key(Key::F6, true)));
    CHECK(k.quickSave.pressedBy(key(Key::F5, true)));
    CHECK(k.quickLoad.pressedBy(key(Key::F9, true)));
    CHECK(k.calendarBook.pressedBy(key(Key::T, true)));
    CHECK(k.reference.pressedBy(key(Key::Z, true)));
    CHECK(k.spellbook.pressedBy(key(Key::B, true)));
    CHECK(k.nextCharacter.pressedBy(key(Key::Tab, true)));
    CHECK(k.statsPage.pressedBy(key(Key::P, true)));
    CHECK_FALSE(k.statsPage.pressedBy(key(Key::S, true)));
    CHECK(k.skillsPage.pressedBy(key(Key::K, true)));
    CHECK(k.inventoryPage.pressedBy(key(Key::I, true)));
    CHECK(k.awardsPage.pressedBy(key(Key::V, true)));
    CHECK(k.modifiersPage.pressedBy(key(Key::O, true)));
    CHECK(k.takeGold.pressedBy(key(Key::G, true)));
    CHECK(k.rest.pressedBy(key(Key::R, true)));
    CHECK(k.turnBased.pressedBy(key(Key::Enter, true)));
    CHECK(k.passTurn.pressedBy(key(Key::X, true)));
    CHECK(k.jump.pressedBy(key(Key::LeftShift, true)));
    CHECK(k.walk.pressedBy(key(Key::LeftCtrl, true)));
    CHECK(k.trigger.pressedBy(key(Key::Space, true)));
    CHECK(k.lookUp.pressedBy(key(Key::PageDown, true)));
    CHECK(k.lookDown.pressedBy(key(Key::Delete, true)));
    CHECK(k.centerView.pressedBy(key(Key::End, true)));
    CHECK(k.yell.pressedBy(key(Key::Y, true)));
    CHECK(k.attack.pressedBy(key(Key::F, true)));
    CHECK(k.zoomIn.pressedBy(key(Key::Equals, true)));
    CHECK(k.zoomIn.pressedBy(key(Key::KeypadPlus, true)));
    CHECK(k.zoomOut.pressedBy(key(Key::Minus, true)));
    CHECK(k.hireling1.pressedBy(key(Key::Digit5, true)));
    CHECK(k.hireling2.pressedBy(key(Key::Digit6, true)));
    // A list of inputs; Escape is never bound.
    const auto list = mm6r::app::parseControlKeys(R"({"forward": ["Up", "MouseMiddle"]})", "controls.json");
    REQUIRE(list);
    CHECK(list.value().forward.pressedBy(button(MouseButton::Middle, true)));
    CHECK_FALSE(list.value().forward.pressedBy(key(Key::W, true)));
    CHECK_FALSE(mm6r::app::parseControlKeys(R"({"rest": "Escape"})", "controls.json"));
    CHECK_FALSE(mm6r::app::parseControlKeys(R"({"forward": ["Up", "Nope"]})", "controls.json"));
    CHECK_FALSE(mm6r::app::parseControlKeys(R"({"freeLook": "Nope"})", "controls.json"));
    CHECK_FALSE(mm6r::app::parseControlKeys(R"({"freeLook": 5})", "controls.json"));
    CHECK_FALSE(mm6r::app::parseControlKeys("[", "controls.json"));
    CHECK_FALSE(mm6r::app::parseControlKeys(R"({"noSuchCommand": "A"})", "controls.json"));
}

TEST_CASE("Controls: Page Up, Insert or the left Alt, and Home fly up, down and land") {
    Controls controls;
    controls.handle(key(Key::PageUp, true));
    CHECK(controls.motion().rise == doctest::Approx(1.0f));
    controls.handle(key(Key::PageUp, false));
    controls.handle(key(Key::LeftAlt, true));
    CHECK(controls.motion().rise == doctest::Approx(-1.0f));
    controls.handle(key(Key::LeftAlt, false));
    controls.handle(key(Key::Insert, true));
    CHECK(controls.motion().rise == doctest::Approx(-1.0f));
    controls.handle(key(Key::Insert, false));
    CHECK(controls.motion().rise == doctest::Approx(0.0f));
    CHECK_FALSE(controls.motion().land);
    controls.handle(key(Key::Home, true));
    CHECK(controls.motion().land);
    CHECK(mm6r::platform::keyNamed("LeftAlt") == Key::LeftAlt);
    CHECK(mm6r::platform::nameOf(Key::Insert) == "Insert");
}

TEST_CASE("commands: every one of ControlKeys, by the names the settings read") {
    const auto all = mm6r::app::commands();
    CHECK(all.size() == 53);
    CHECK(all.front().name == "forward");
    const mm6r::app::ControlKeys keys;
    CHECK(&(keys.*(all.front().binding)) == &keys.forward);
    CHECK(mm6r::app::mayShareKeys("trigger", "takeAll"));
    CHECK(mm6r::app::mayShareKeys("takeGold", "jump"));
    CHECK_FALSE(mm6r::app::mayShareKeys("takeAll", "takeGold"));
    CHECK_FALSE(mm6r::app::mayShareKeys("jump", "trigger"));
    CHECK(mm6r::app::mayShareKeys("strafeHold", "castAtClick"));
    CHECK(mm6r::app::mayShareKeys("castAtClick", "strafeHold"));
    CHECK_FALSE(mm6r::app::mayShareKeys("castAtClick", "walk"));
}

TEST_CASE("Controls: the cast at a click is held (the exe's Ctrl with the click)") {
    Controls controls;
    CHECK(controls.keys().castAtClick.pressedBy(key(Key::RightCtrl, true)));
    CHECK_FALSE(controls.castAtClickHeld());
    controls.handle(key(Key::RightCtrl, true));
    CHECK(controls.castAtClickHeld());
    CHECK(controls.motion().run); // the left Ctrl walks, not the right
    controls.handle(key(Key::RightCtrl, false));
    CHECK_FALSE(controls.castAtClickHeld());
}

TEST_CASE("Controls: the strafe held turns the turning keys into steps aside (the exe's Ctrl)") {
    mm6r::app::ControlKeys keys;
    keys.strafeHold = mm6r::app::Binding::ofKey(Key::LeftCtrl);
    keys.walk = {};
    Controls controls(keys);
    controls.handle(key(Key::Left, true));
    CHECK(controls.motion().turn == doctest::Approx(1.0f));
    CHECK(controls.motion().strafe == doctest::Approx(0.0f));
    controls.handle(key(Key::LeftCtrl, true));
    CHECK(controls.motion().turn == doctest::Approx(0.0f));
    CHECK(controls.motion().strafe == doctest::Approx(-1.0f));
    controls.handle(key(Key::A, true)); // a step left as well: no faster
    CHECK(controls.motion().strafe == doctest::Approx(-1.0f));
    controls.handle(key(Key::LeftCtrl, false));
    CHECK(controls.motion().turn == doctest::Approx(1.0f));
}

TEST_CASE("Controls: always running or not, the run held the other way (the exe's Shift)") {
    mm6r::app::ControlKeys keys;
    keys.runHold = mm6r::app::Binding::ofKeys({Key::LeftShift, Key::RightShift});
    keys.jump = mm6r::app::Binding::ofKey(Key::X);
    Controls controls(keys);
    CHECK(controls.motion().run); // always running at first
    controls.handle(key(Key::RightShift, true));
    CHECK_FALSE(controls.motion().run);
    controls.handle(key(Key::RightShift, false));
    controls.setAlwaysRun(false);
    CHECK_FALSE(controls.motion().run);
    controls.handle(key(Key::LeftShift, true));
    CHECK(controls.motion().run);
    // The walk key's switch the other way too.
    controls.handle(key(Key::LeftCtrl, true));
    CHECK_FALSE(controls.motion().run);
    // The jump in the air flies up, as asked.
    CHECK(controls.motion().jumpFlies);
    controls.setJumpFlies(false);
    CHECK_FALSE(controls.motion().jumpFlies);
}

TEST_CASE("bind: a key into a command's slot, off every other that may not share it") {
    using mm6r::app::Input;
    mm6r::app::ControlKeys keys;
    // X, the pass of a turn's, to the jump's first slot: off the pass.
    mm6r::app::bind(keys, "jump", 0, Input{.key = Key::X, .button = std::nullopt});
    CHECK(mm6r::app::bindingText(keys.jump) == "X");
    CHECK(keys.passTurn.inputs.empty());
    // A second key; the first kept.
    mm6r::app::bind(keys, "jump", 1, Input{.key = Key::RightShift, .button = std::nullopt});
    CHECK(mm6r::app::bindingText(keys.jump) == "X, RightShift");
    // The same key into the other slot moves there.
    mm6r::app::bind(keys, "jump", 0, Input{.key = Key::RightShift, .button = std::nullopt});
    CHECK(mm6r::app::bindingText(keys.jump) == "RightShift");
    // Space to the rest: off the trigger, kept on Take All (a chest's).
    mm6r::app::bind(keys, "rest", 0, Input{.key = Key::Space, .button = std::nullopt});
    CHECK(mm6r::app::bindingText(keys.rest) == "Space");
    CHECK(keys.trigger.inputs.empty());
    CHECK(mm6r::app::bindingText(keys.takeAll) == "Space");
    // A mouse button; Escape never.
    mm6r::app::bind(keys, "attack", 1, Input{.key = std::nullopt, .button = MouseButton::Middle});
    CHECK(mm6r::app::bindingText(keys.attack) == "F, MouseMiddle");
    mm6r::app::bind(keys, "attack", 0, Input{.key = Key::Escape, .button = std::nullopt});
    CHECK(mm6r::app::bindingText(keys.attack) == "F, MouseMiddle");
    // A second slot of a command with none goes first.
    mm6r::app::bind(keys, "castNonCombat", 1, Input{.key = Key::H, .button = std::nullopt});
    CHECK(mm6r::app::bindingText(keys.castNonCombat) == "H");
    mm6r::app::unbind(keys, "attack", 0);
    CHECK(mm6r::app::bindingText(keys.attack) == "MouseMiddle");
    mm6r::app::unbind(keys, "attack", 0);
    CHECK(mm6r::app::bindingText(keys.attack).empty());
    mm6r::app::bind(keys, "nothing", 0, Input{.key = Key::H, .button = std::nullopt});
    CHECK(mm6r::app::bindingText(keys.castNonCombat) == "H");
}

TEST_CASE("Controls: bound anew, the keys held let go; the mouse faster, slower, inverted") {
    Controls controls;
    controls.handle(key(Key::W, true));
    CHECK(controls.motion().forward == doctest::Approx(1.0f));
    mm6r::app::ControlKeys keys;
    keys.forward = mm6r::app::Binding::ofKey(Key::Up);
    controls.setKeys(keys);
    CHECK(controls.motion().forward == doctest::Approx(0.0f));
    controls.handle(key(Key::W, true));
    CHECK(controls.motion().forward == doctest::Approx(0.0f));
    controls.setFreeLook(true);
    controls.setLook(2.0f, true);
    controls.handle(mouse(10.0f, 5.0f));
    const auto look = controls.takeLook();
    CHECK(look.x == doctest::Approx(-20.0f * Controls::kLookSpeed));
    CHECK(look.y == doctest::Approx(10.0f * Controls::kLookSpeed));
}
