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
    controls.handle(key(Key::F, true)); // free look on
    controls.handle(key(Key::W, true));
    // In a house: what is pressed or moved there does nothing, what is let
    // go is let go.
    controls.release(key(Key::A, true));
    controls.release(key(Key::W, false));
    controls.release(mouse(200.0f, -50.0f));
    controls.release(key(Key::F, true));
    CHECK(controls.motion().forward == doctest::Approx(0.0f));
    CHECK(controls.motion().strafe == doctest::Approx(0.0f));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
    CHECK(controls.freeLook()); // kept as it was
    // Back outside the mouse looks again.
    controls.handle(mouse(10.0f, 0.0f));
    CHECK(controls.takeLook().x == doctest::Approx(-10.0f * Controls::kLookSpeed));
}

TEST_CASE("Controls act once per press of Space") {
    Controls controls;
    CHECK_FALSE(controls.takeAct());
    controls.handle(key(Key::Space, true));
    CHECK(controls.takeAct());
    CHECK_FALSE(controls.takeAct());
}

TEST_CASE("Controls look with the mouse only while free look is on") {
    Controls controls;
    CHECK_FALSE(controls.freeLook());
    controls.handle(mouse(50.0f, 0.0f));
    controls.handle(button(MouseButton::Right, true)); // no longer looks
    controls.handle(mouse(50.0f, 0.0f));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
    controls.handle(key(Key::F, true));
    controls.handle(key(Key::F, false));
    CHECK(controls.freeLook());
    controls.handle(mouse(-10.0f, -10.0f)); // left and up
    const auto look = controls.takeLook();
    CHECK(look.x == doctest::Approx(10.0f * Controls::kLookSpeed));
    CHECK(look.y == doctest::Approx(10.0f * Controls::kLookSpeed));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
    controls.handle(key(Key::F, true)); // off again
    CHECK_FALSE(controls.freeLook());
    controls.handle(mouse(30.0f, 0.0f));
    CHECK(controls.takeLook().x == doctest::Approx(0.0f));
}

TEST_CASE("Controls: the free look key is the one chosen") {
    Controls controls(mm6r::app::ControlKeys{.freeLook = Key::G});
    controls.handle(key(Key::F, true));
    CHECK_FALSE(controls.freeLook());
    controls.handle(key(Key::G, true));
    CHECK(controls.freeLook());
}

TEST_CASE("Controls: the keys of the commands from JSON") {
    const auto keys = mm6r::app::parseControlKeys(R"({"freeLook": "Tab"})", "controls.json");
    REQUIRE(keys);
    CHECK(keys.value().freeLook == Key::Tab);
    const auto kept = mm6r::app::parseControlKeys("{}", "controls.json");
    REQUIRE(kept);
    CHECK(kept.value().freeLook == Key::F);
    CHECK_FALSE(mm6r::app::parseControlKeys(R"({"freeLook": "Nope"})", "controls.json"));
    CHECK_FALSE(mm6r::app::parseControlKeys(R"({"freeLook": 5})", "controls.json"));
    CHECK_FALSE(mm6r::app::parseControlKeys("[", "controls.json"));
}
