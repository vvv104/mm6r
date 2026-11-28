#include "mm6r/app/game_menu.h"

#include <array>
#include <utility>

namespace mm6r::app {

std::optional<MenuButton> menuButtonOf(std::string_view command) noexcept {
    constexpr std::array<std::pair<std::string_view, MenuButton>, kMenuButtons> kCommands{{
        {"menu.resume", MenuButton::Resume},
        {"menu.new", MenuButton::NewGame},
        {"menu.load", MenuButton::Load},
        {"menu.save", MenuButton::Save},
        {"menu.controls", MenuButton::Controls},
        {"menu.quit", MenuButton::Quit},
    }};
    for (const auto& [name, button] : kCommands) {
        if (name == command) {
            return button;
        }
    }
    return std::nullopt;
}

MenuOutcome GameMenu::press(MenuButton button) noexcept {
    switch (button) {
    case MenuButton::Resume:
        return MenuOutcome::Close;
    case MenuButton::NewGame:
    case MenuButton::Quit:
        // A second click of the same button does it; the first asks for it
        // (the exe's).
        if (m_asked == button) {
            return button == MenuButton::NewGame ? MenuOutcome::NewGame : MenuOutcome::Quit;
        }
        m_asked = button;
        return MenuOutcome::AskAgain;
    case MenuButton::Load:
    case MenuButton::Save:
    case MenuButton::Controls:
        break;
    }
    return MenuOutcome::NotYet;
}

} // namespace mm6r::app
