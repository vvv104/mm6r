#include "mm6r/app/controls.h"

#include <doctest/doctest.h>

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
    controls.handle(key(Key::Space, true));
    auto motion = controls.motion();
    CHECK(motion.forward == doctest::Approx(1.0f));
    CHECK(motion.strafe == doctest::Approx(-1.0f));
    CHECK(motion.turn == doctest::Approx(-1.0f));
    CHECK(motion.jump);
    controls.handle(key(Key::Down, true)); // back cancels forward
    controls.handle(key(Key::W, false));
    controls.handle(key(Key::Space, false));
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

TEST_CASE("Controls: Space jumps and acts on nothing; X does nothing") {
    Controls controls;
    controls.handle(key(Key::Space, true));
    CHECK(controls.motion().jump);
    CHECK_FALSE(controls.takeAction());
    controls.handle(key(Key::Space, false));
    controls.handle(key(Key::X, true));
    CHECK_FALSE(controls.motion().jump);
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

TEST_CASE("Controls: the left button acts, the right casts, once a press") {
    Controls controls;
    controls.handle(button(MouseButton::Left, true));
    controls.handle(button(MouseButton::Left, false));
    CHECK(controls.takeAction());
    CHECK_FALSE(controls.takeAction());
    CHECK_FALSE(controls.takeCastCombat());
    controls.handle(button(MouseButton::Right, true));
    CHECK(controls.takeCastCombat());
    CHECK_FALSE(controls.takeCastNonCombat()); // bound to nothing at first
    mm6r::app::ControlKeys keys;
    keys.castNonCombat = mm6r::app::Binding::ofButton(MouseButton::Middle);
    Controls bound(keys);
    bound.handle(button(MouseButton::Middle, true));
    CHECK(bound.takeCastNonCombat());
}

TEST_CASE("Controls: the keys of the commands from JSON") {
    const auto keys = mm6r::app::parseControlKeys(
        R"({"freeLook": "Tab", "action": "Space", "castNonCombat": "MouseMiddle", "castCombat": null})",
        "controls.json");
    REQUIRE(keys);
    CHECK(keys.value().freeLook.key == Key::Tab);
    CHECK(keys.value().action.key == Key::Space);
    CHECK_FALSE(keys.value().action.button.has_value());
    CHECK(keys.value().castNonCombat.button == MouseButton::Middle);
    CHECK_FALSE(keys.value().castCombat.key.has_value());
    CHECK_FALSE(keys.value().castCombat.button.has_value());
    const auto kept = mm6r::app::parseControlKeys("{}", "controls.json");
    REQUIRE(kept);
    CHECK(kept.value().freeLook.key == Key::CapsLock);
    CHECK(kept.value().action.button == MouseButton::Left);
    CHECK(kept.value().castCombat.button == MouseButton::Right);
    CHECK(kept.value().turnLeft.key == Key::Q);
    CHECK(kept.value().fullscreen.key == Key::F11);
    CHECK_FALSE(mm6r::app::parseControlKeys(R"({"freeLook": "Nope"})", "controls.json"));
    CHECK_FALSE(mm6r::app::parseControlKeys(R"({"freeLook": 5})", "controls.json"));
    CHECK_FALSE(mm6r::app::parseControlKeys("[", "controls.json"));
}
