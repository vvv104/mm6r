#include "mm6r/app/settings_window.h"

#include <doctest/doctest.h>

#include <ostream>

using mm6r::app::KeyPreset;
using mm6r::app::SettingsModel;
using mm6r::app::SettingsTab;
using mm6r::app::Volume;
using mm6r::platform::Event;
using mm6r::platform::Key;
using mm6r::platform::MouseButton;

namespace {

mm6r::app::Settings someSettings() {
    mm6r::app::Settings settings;
    settings.musicVolume = 50;
    settings.soundVolume = 100;
    settings.voiceVolume = 100;
    settings.mouseSpeed = 100;
    return settings;
}

Event keyDown(Key key) {
    return {.type = Event::Type::KeyDown, .key = key};
}

} // namespace

TEST_CASE("SettingsModel: the volumes and the mouse's speed by the original's ten levels") {
    SettingsModel model;
    model.open(someSettings());
    CHECK_FALSE(model.takeChanged());
    CHECK(SettingsModel::level(50) == 5);
    CHECK(SettingsModel::level(100) == 9);
    CHECK(SettingsModel::percentOf(3) == 33);
    model.stepVolume(Volume::Music, -2);
    CHECK(model.volume(Volume::Music) == 33);
    CHECK(model.settings().musicVolume == 33);
    CHECK(model.takeChanged());
    CHECK_FALSE(model.takeChanged());
    model.stepVolume(Volume::Sound, 3);
    CHECK(model.volume(Volume::Sound) == 100);
    model.setVolume(Volume::Voice, -5);
    CHECK(model.volume(Volume::Voice) == 0);
    CHECK(SettingsModel::mouseLevel(100) == 3);
    CHECK(SettingsModel::mouseLevel(10) == 0);
    CHECK(SettingsModel::mouseLevel(130) == 4); // nearer 150 than 100
    CHECK(SettingsModel::mouseLevel(1000) == 9);
    model.stepMouseSpeed(1);
    CHECK(model.settings().mouseSpeed == 150);
    model.stepMouseSpeed(-20);
    CHECK(model.settings().mouseSpeed == 25);
    model.stepMouseSpeed(100);
    CHECK(model.settings().mouseSpeed == 400);
    model.setMouseLevel(2);
    CHECK(model.settings().mouseSpeed == 75);
    // Every speed within the bounds the ini keeps.
    for (const int speed : SettingsModel::kMouseSpeeds) {
        CHECK(speed >= mm6r::app::kLeastMouseSpeed);
        CHECK(speed <= mm6r::app::kMostMouseSpeed);
    }
    model.toggleInvertMouse();
    CHECK(model.settings().invertMouse);
    model.toggleWalkSound();
    (void)model.takeChanged();
    model.toggleBilinearFiltering();
    CHECK(model.takeChanged());
    CHECK_FALSE(model.settings().bilinearFiltering);
    CHECK(model.opened().bilinearFiltering);
    model.toggleShowDamage();
    CHECK_FALSE(model.settings().walkSound);
    CHECK_FALSE(model.settings().showDamage);
    model.toggleShowOutline();
    model.toggleSkipIntro();
    model.toggleUseSystemCursor();
    CHECK_FALSE(model.settings().useSystemCursor);
    CHECK_FALSE(model.settings().showOutline);
    CHECK(model.settings().skipIntro);
    CHECK(model.preset() == KeyPreset::Modern);
    model.toggleAlwaysRun();
    CHECK_FALSE(model.settings().alwaysRun);
    CHECK_FALSE(model.preset().has_value()); // the modern keys, walking
    model.toggleAlwaysRun();
    CHECK(model.preset() == KeyPreset::Modern);
    model.toggleJumpFlies();
    CHECK_FALSE(model.settings().jumpFlies);
    CHECK_FALSE(model.preset().has_value()); // the modern keys, no flight by the jump
    model.toggleJumpFlies();
    model.toggleAlwaysRun();
    // What it opened on, for Back.
    CHECK(model.opened().musicVolume == 50);
    CHECK(model.opened().alwaysRun);
}

TEST_CASE("SettingsModel: the presets, and keys of the player's own") {
    SettingsModel model;
    model.open(someSettings());
    CHECK(model.preset() == KeyPreset::Modern);
    model.applyPreset(KeyPreset::Classic);
    CHECK(model.preset() == KeyPreset::Classic);
    CHECK(model.takeChanged());
    // The original's jump.
    CHECK(model.settings().keys.jump.pressedBy(keyDown(Key::X)));
    CHECK(model.settings().keys.strafeHold.pressedBy(keyDown(Key::RightCtrl)));
    CHECK(model.settings().keys.castAtClick.pressedBy(keyDown(Key::LeftCtrl)));
    CHECK(model.settings().keys.castAtClick.pressedBy(keyDown(Key::RightCtrl)));
    CHECK(model.settings().keys.runHold.pressedBy(keyDown(Key::LeftShift)));
    CHECK(model.settings().keys.spellbook.pressedBy(keyDown(Key::C)));
    CHECK(model.settings().keys.walk.inputs.empty());
    CHECK_FALSE(model.settings().alwaysRun);
    CHECK_FALSE(model.settings().jumpFlies); // the original's jump does nothing in the air
    // Every key of the classic one command's only, a chest's aside.
    const auto& all = mm6r::app::commands();
    for (const auto& a : all) {
        for (const auto& b : all) {
            if (a.name == b.name || mm6r::app::mayShareKeys(a.name, b.name)) {
                continue;
            }
            for (const auto& input : (model.settings().keys.*(a.binding)).inputs) {
                CAPTURE(a.name);
                CAPTURE(b.name);
                for (const auto& other : (model.settings().keys.*(b.binding)).inputs) {
                    CHECK_FALSE((input.key == other.key && input.button == other.button));
                }
            }
        }
    }
    model.wait(0, 0);
    CHECK(model.handleWaiting(keyDown(Key::H)));
    CHECK_FALSE(model.preset().has_value());
    model.applyPreset(KeyPreset::Modern);
    CHECK(model.preset() == KeyPreset::Modern);
}

TEST_CASE("SettingsModel: the list of keys scrolled, a slot waiting for a key, bound or let be") {
    SettingsModel model;
    model.open(someSettings());
    const auto count = mm6r::app::commands().size();
    model.scroll(-3);
    CHECK(model.top() == 0);
    model.scroll(5);
    CHECK(model.top() == 5);
    model.scroll(1000);
    CHECK(model.top() == count - SettingsModel::kRows);
    model.scroll(-1000);
    // Row 6 is the jump.
    REQUIRE(mm6r::app::commands()[6].name == "jump");
    model.wait(6, 1);
    REQUIRE(model.waiting().has_value());
    CHECK(model.waiting()->command == 6);
    CHECK(model.waiting()->slot == 1);
    // What is not a press waits on.
    CHECK_FALSE(model.handleWaiting({.type = Event::Type::MouseMoved}));
    CHECK(model.waiting().has_value());
    CHECK(model.handleWaiting(keyDown(Key::RightShift)));
    CHECK_FALSE(model.waiting().has_value());
    CHECK(mm6r::app::bindingText(model.settings().keys.jump) == "LeftShift, RightShift");
    // A click on the slot waiting ends the wait; a mouse button binds.
    model.wait(6, 0);
    model.wait(6, 0);
    CHECK_FALSE(model.waiting().has_value());
    model.wait(6, 0);
    CHECK(model.handleWaiting({.type = Event::Type::MouseDown, .button = MouseButton::Right}));
    CHECK_FALSE(model.waiting().has_value());
    model.wait(6, 0);
    CHECK(model.handleWaiting({.type = Event::Type::MouseDown, .button = MouseButton::Left}));
    CHECK_FALSE(model.waiting().has_value());
    CHECK(mm6r::app::bindingText(model.settings().keys.jump) == "LeftShift, RightShift");
    model.wait(6, 0);
    CHECK(model.handleWaiting({.type = Event::Type::MouseDown, .button = MouseButton::Middle}));
    CHECK(mm6r::app::bindingText(model.settings().keys.jump) == "MouseMiddle, RightShift");
    // Escape takes the key off; rows shown from the top scrolled to.
    model.scroll(2);
    model.wait(4, 0);
    CHECK(model.handleWaiting(keyDown(Key::Escape)));
    CHECK_FALSE(model.waiting().has_value());
    CHECK(mm6r::app::bindingText(model.settings().keys.jump) == "RightShift");
    // Another page ends the wait.
    model.wait(0, 0);
    model.setTab(SettingsTab::Audio);
    CHECK_FALSE(model.waiting().has_value());
    // A row past the list does nothing.
    model.wait(1000, 0);
    CHECK_FALSE(model.waiting().has_value());
}
