#include "mm6r/app/game_menu.h"

#include <doctest/doctest.h>

#include <ostream>

using mm6r::app::GameMenu;
using mm6r::app::MenuButton;
using mm6r::app::MenuOutcome;

TEST_CASE("the game menu opens with Resume lit and lights what the pointer was on last") {
    GameMenu menu;
    CHECK(menu.lit() == MenuButton::Resume);
    menu.point(MenuButton::Quit);
    CHECK(menu.lit() == MenuButton::Quit);
    menu.point(MenuButton::Load);
    CHECK(menu.lit() == MenuButton::Load);
}

TEST_CASE("Resume closes the game menu at once") {
    GameMenu menu;
    CHECK(menu.press(MenuButton::Resume) == MenuOutcome::Close);
}

TEST_CASE("New Game and Quit ask to be clicked again") {
    GameMenu menu;
    CHECK(menu.press(MenuButton::NewGame) == MenuOutcome::AskAgain);
    CHECK(menu.press(MenuButton::NewGame) == MenuOutcome::NewGame);
    GameMenu other;
    CHECK(other.press(MenuButton::Quit) == MenuOutcome::AskAgain);
    CHECK(other.press(MenuButton::Quit) == MenuOutcome::Quit);
}

TEST_CASE("the second click awaited is of the button clicked last") {
    GameMenu menu;
    CHECK(menu.press(MenuButton::NewGame) == MenuOutcome::AskAgain);
    CHECK(menu.press(MenuButton::Quit) == MenuOutcome::AskAgain);
    CHECK(menu.press(MenuButton::NewGame) == MenuOutcome::AskAgain);
    CHECK(menu.press(MenuButton::NewGame) == MenuOutcome::NewGame);
}

TEST_CASE("loading, saving and the controls are still to come") {
    GameMenu menu;
    CHECK(menu.press(MenuButton::Load) == MenuOutcome::NotYet);
    CHECK(menu.press(MenuButton::Save) == MenuOutcome::NotYet);
    CHECK(menu.press(MenuButton::Controls) == MenuOutcome::NotYet);
}

TEST_CASE("menuButtonOf names the buttons of the menu's layout") {
    using mm6r::app::menuButtonOf;
    CHECK(menuButtonOf("menu.resume") == MenuButton::Resume);
    CHECK(menuButtonOf("menu.new") == MenuButton::NewGame);
    CHECK(menuButtonOf("menu.load") == MenuButton::Load);
    CHECK(menuButtonOf("menu.save") == MenuButton::Save);
    CHECK(menuButtonOf("menu.controls") == MenuButton::Controls);
    CHECK(menuButtonOf("menu.quit") == MenuButton::Quit);
    CHECK_FALSE(menuButtonOf("qr.exit").has_value());
}
