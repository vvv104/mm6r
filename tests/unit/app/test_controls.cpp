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

Event mouse(float x, float y) {
    return {.type = Event::Type::MouseMoved, .position = {x, y}};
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
    controls.handle(key(Key::X, true));
    auto motion = controls.motion();
    CHECK(motion.forward == doctest::Approx(1.0f));
    CHECK(motion.strafe == doctest::Approx(-1.0f));
    CHECK(motion.turn == doctest::Approx(-1.0f));
    CHECK(motion.jump);
    controls.handle(key(Key::Down, true)); // back cancels forward
    controls.handle(key(Key::W, false));
    controls.handle(key(Key::X, false));
    motion = controls.motion();
    CHECK(motion.forward == doctest::Approx(-1.0f));
    CHECK_FALSE(motion.jump);
}

TEST_CASE("Controls let go, without walking or looking, while the party is busy") {
    Controls controls;
    controls.handle(key(Key::W, true));
    controls.handle(button(MouseButton::Right, true));
    controls.handle(mouse(100.0f, 100.0f));
    // In a house: what is pressed or moved there does nothing, what is let
    // go is let go.
    controls.release(key(Key::A, true));
    controls.release(button(MouseButton::Right, false));
    controls.release(key(Key::W, false));
    controls.release(mouse(300.0f, 50.0f));
    CHECK(controls.motion().forward == doctest::Approx(0.0f));
    CHECK(controls.motion().strafe == doctest::Approx(0.0f));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
    // Back outside the mouse does not look, and pressing again looks from
    // where the pointer is, not from where it was before the house.
    controls.handle(mouse(310.0f, 50.0f));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
    controls.handle(button(MouseButton::Right, true));
    controls.handle(mouse(320.0f, 50.0f));
    CHECK(controls.takeLook().x == doctest::Approx(-10.0f * Controls::kLookSpeed));
}

TEST_CASE("Controls act once per press of Space") {
    Controls controls;
    CHECK_FALSE(controls.takeAct());
    controls.handle(key(Key::Space, true));
    CHECK(controls.takeAct());
    CHECK_FALSE(controls.takeAct());
}

TEST_CASE("Controls look with the mouse only while the right button is held") {
    Controls controls;
    controls.handle(mouse(100.0f, 100.0f));
    controls.handle(mouse(150.0f, 100.0f));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
    controls.handle(button(MouseButton::Right, true));
    controls.handle(mouse(140.0f, 90.0f)); // left and up
    const auto look = controls.takeLook();
    CHECK(look.x == doctest::Approx(10.0f * Controls::kLookSpeed));
    CHECK(look.y == doctest::Approx(10.0f * Controls::kLookSpeed));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
    controls.handle(button(MouseButton::Right, false));
    controls.handle(mouse(0.0f, 0.0f));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
}
