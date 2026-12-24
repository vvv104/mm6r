// Translation of SDL events into platform events. Only the SDL event queue is
// initialized, so the test needs no display.

#include "mm6r/platform/window.h"

#include <SDL3/SDL.h>
#include <doctest/doctest.h>

#include <optional>
#include <ostream>
#include <string>

using mm6r::platform::Event;
using mm6r::platform::Key;
using mm6r::platform::MouseButton;
using mm6r::platform::pollEvent;

namespace {

struct EventQueue {
    EventQueue() { REQUIRE(SDL_Init(SDL_INIT_EVENTS)); }
    ~EventQueue() { SDL_Quit(); }

    EventQueue(const EventQueue&) = delete;
    EventQueue& operator=(const EventQueue&) = delete;

    static void push(SDL_Event event) { REQUIRE(SDL_PushEvent(&event)); }
};

SDL_Event keyEvent(SDL_EventType type, SDL_Keycode key, SDL_Keymod mod) {
    SDL_Event event{};
    event.key.type = type;
    event.key.key = key;
    event.key.mod = mod;
    event.key.down = type == SDL_EVENT_KEY_DOWN;
    return event;
}

} // namespace

TEST_CASE("platform: key events carry the key and modifiers") {
    const EventQueue queue;
    EventQueue::push(keyEvent(SDL_EVENT_KEY_DOWN, SDLK_C, SDL_KMOD_LCTRL | SDL_KMOD_RSHIFT));
    EventQueue::push(keyEvent(SDL_EVENT_KEY_UP, SDLK_ESCAPE, SDL_KMOD_NONE));
    EventQueue::push(keyEvent(SDL_EVENT_KEY_DOWN, SDLK_F13, SDL_KMOD_NONE)); // no key of ours

    const auto down = pollEvent();
    REQUIRE(down.has_value());
    CHECK(down->type == Event::Type::KeyDown);
    CHECK(down->key == Key::C);
    CHECK(down->modifiers == (mm6r::platform::kModCtrl | mm6r::platform::kModShift));

    const auto up = pollEvent();
    REQUIRE(up.has_value());
    CHECK(up->type == Event::Type::KeyUp);
    CHECK(up->key == Key::Escape);

    const auto other = pollEvent();
    REQUIRE(other.has_value());
    CHECK(other->key == Key::Unknown);
    CHECK_FALSE(pollEvent().has_value());
}

TEST_CASE("platform: movement keys are translated") {
    const EventQueue queue;
    for (const SDL_Keycode key : {SDLK_W, SDLK_A, SDLK_S, SDLK_D, SDLK_Q, SDLK_E, SDLK_G}) {
        EventQueue::push(keyEvent(SDL_EVENT_KEY_DOWN, key, SDL_KMOD_NONE));
    }
    for (const Key expected : {Key::W, Key::A, Key::S, Key::D, Key::Q, Key::E, Key::G}) {
        const auto event = pollEvent();
        REQUIRE(event.has_value());
        CHECK(event->key == expected);
    }
}

TEST_CASE("platform: mouse events carry position, button and wheel") {
    const EventQueue queue;
    SDL_Event motion{};
    motion.motion.type = SDL_EVENT_MOUSE_MOTION;
    motion.motion.x = 12.5f;
    motion.motion.y = 40.0f;
    motion.motion.xrel = -3.0f;
    motion.motion.yrel = 2.0f;
    EventQueue::push(motion);

    SDL_Event press{};
    press.button.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    press.button.button = SDL_BUTTON_RIGHT;
    press.button.down = true;
    EventQueue::push(press);

    SDL_Event release{};
    release.button.type = SDL_EVENT_MOUSE_BUTTON_UP;
    release.button.button = SDL_BUTTON_MIDDLE;
    EventQueue::push(release);

    SDL_Event wheel{};
    wheel.wheel.type = SDL_EVENT_MOUSE_WHEEL;
    wheel.wheel.x = 0.0f;
    wheel.wheel.y = -2.0f;
    wheel.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
    EventQueue::push(wheel);

    const auto moved = pollEvent();
    REQUIRE(moved.has_value());
    CHECK(moved->type == Event::Type::MouseMoved);
    CHECK(moved->position.x == doctest::Approx(12.5f));
    CHECK(moved->position.y == doctest::Approx(40.0f));
    CHECK(moved->motion.x == doctest::Approx(-3.0f));
    CHECK(moved->motion.y == doctest::Approx(2.0f));

    const auto down = pollEvent();
    REQUIRE(down.has_value());
    CHECK(down->type == Event::Type::MouseDown);
    CHECK(down->button == MouseButton::Right);

    const auto up = pollEvent();
    REQUIRE(up.has_value());
    CHECK(up->type == Event::Type::MouseUp);
    CHECK(up->button == MouseButton::Middle);

    const auto scrolled = pollEvent();
    REQUIRE(scrolled.has_value());
    CHECK(scrolled->type == Event::Type::MouseWheel);
    CHECK(scrolled->wheel.y == doctest::Approx(-2.0f));
}

TEST_CASE("platform: keys by their names") {
    CHECK(mm6r::platform::keyNamed("F") == Key::F);
    CHECK(mm6r::platform::keyNamed("Space") == Key::Space);
    CHECK(mm6r::platform::keyNamed("Left") == Key::Left);
    CHECK(mm6r::platform::nameOf(Key::J) == "J");
    CHECK(mm6r::platform::nameOf(Key::CapsLock) == "CapsLock");
    CHECK(mm6r::platform::nameOf(Key::Unknown).empty());
    CHECK(mm6r::platform::keyNamed("CapsLock") == Key::CapsLock);
    CHECK(mm6r::platform::keyNamed("F11") == Key::F11);
    CHECK(mm6r::platform::keyNamed("F6") == Key::F6);
    CHECK(mm6r::platform::keyNamed("T") == Key::T);
    CHECK(mm6r::platform::keyNamed("I") == Key::I);
    CHECK(mm6r::platform::keyNamed("K") == Key::K);
    CHECK(mm6r::platform::nameOf(Key::U) == "U");
    CHECK(mm6r::platform::nameOf(Key::B) == "B");
    CHECK(mm6r::platform::nameOf(Key::F6) == "F6");
    CHECK_FALSE(mm6r::platform::keyNamed("f").has_value());
    CHECK_FALSE(mm6r::platform::keyNamed("F13").has_value());
}

TEST_CASE("platform: every key has a name of its own, read back as itself") {
    // Escape and Backspace are no one's to bind, but named all the same.
    for (int value = static_cast<int>(Key::Escape); value <= static_cast<int>(Key::KeypadPeriod); ++value) {
        const auto key = static_cast<Key>(value);
        if (key == Key::Backspace) {
            continue;
        }
        const auto name = mm6r::platform::nameOf(key);
        CAPTURE(value);
        REQUIRE_FALSE(name.empty());
        CHECK(mm6r::platform::keyNamed(name) == key);
    }
    CHECK(mm6r::platform::keyNamed("RightShift") == Key::RightShift);
    CHECK(mm6r::platform::keyNamed("0") == Key::Digit0);
    CHECK(mm6r::platform::keyNamed("Keypad5") == Key::Keypad5);
}

TEST_CASE("platform: text input events carry UTF-8 text") {
    const EventQueue queue;
    SDL_Event text{};
    text.text.type = SDL_EVENT_TEXT_INPUT;
    text.text.text = "\xC3\xA9"; // e acute
    EventQueue::push(text);

    const auto event = pollEvent();
    REQUIRE(event.has_value());
    CHECK(event->type == Event::Type::TextInput);
    CHECK(event->text == std::string("\xC3\xA9"));
}
